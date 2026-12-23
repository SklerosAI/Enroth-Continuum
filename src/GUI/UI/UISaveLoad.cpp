#include "GUI/UI/UISaveLoad.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/EngineGlobals.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"

#include "Media/Audio/AudioPlayer.h"

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM6GameMenuLayout.h"
#include "GUI/UI/MM6SaveLoadMenu.h"
#include "GUI/UI/MM8SaveLoadMenu.h"

#include "Library/Image/Pcx.h"
#include "Library/Logger/Logger.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/String/Ascii.h"
#include "Utility/Exception.h"

std::array<int, 2> saveload_dlg_xs = {{82, 0}};
std::array<int, 2> saveload_dlg_ys = {{60, 0}};
std::array<int, 2> saveload_dlg_zs = {{460, 640}};
std::array<int, 2> saveload_dlg_ws = {{344, 480}};

GraphicsImage *saveload_ui_ls_saved = nullptr;
GraphicsImage *saveload_ui_x_d = nullptr;

static GraphicsImage *scrollstop = nullptr;

static constexpr std::array<int, 10> mm8SaveSlotRows = {207, 231, 254, 278, 301, 325, 349, 372, 396, 419};

static int saveLoadVisibleSlots() { return engine->gameTitle() == GameTitle::MM8 ? 10 : 7; }

static void drawMM8SaveLoadPanel(bool saving) {
    render->DrawQuad2D(assets->getLocalizedIcon("Lsave640"), {0, 0});
    render->DrawQuad2D(assets->getLocalizedIcon(saving ? "bt_sageU" : "bt_loagU"), {79, 142});
    for (const GUIButton *button : {pBtnLoadSlot, pBtnCancel, pBtnArrowUp, pBtnDownArrow}) {
        const bool hovered = engine->config->gameplay.FixMM8SaveMenuHover.value() && button->rect.contains(mouse->position());
        render->DrawQuad2D(button->vTextures[hovered ? 2 : 1], button->rect.topLeft());
    }
}


/**
 * @return                          Slots to show in the load menu - all saves from the saves folder, sorted by
 *                                  display name with file name as a tie-breaker.
 */
static std::vector<SavegameSlot> loadMenuSlots(bool quarantineDamaged = false) {
    std::vector<SavegameSlot> result;

    if (engine->gameTitle() == GameTitle::MM6)
        return mm6LoadMenuSlots();
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8LoadMenuSlots(quarantineDamaged);

    if (!ufs->exists("saves"))
        return result;

    const auto nativeRoot = engine->gameTitle() == GameTitle::MM7 ? mm7::startupNativeProfileRoot() : std::nullopt;
    std::set<std::string> names;
    for (const auto &entry : ufs->ls("saves")) {
        if (entry.type != FILE_REGULAR)
            continue;
        if (entry.name.ends_with(".mm7"))
            names.insert(entry.name);
        else if (nativeRoot && entry.name.ends_with(".mm7.bak"))
            names.insert(entry.name.substr(0, entry.name.size() - 4));
    }

    for (const std::string &name : names) {
        SavegameSlot slot;
        slot.fileName = name; // loadGame uses the primary name for backup-only slots.

        SaveGameLite save;
        const std::string primary = fmt::format("saves/{}", name);
        try {
            if (!nativeRoot)
                throw Exception("Profile keeps no backups");
            // The header and preview come from the file loadGame loads.
            const auto candidate = preflightMM7SaveSlot(*nativeRoot, name);
            if (!candidate)
                continue;
            deserialize(Blob::copy(candidate->bytes.data(), candidate->bytes.size()), &save, tags::via<SaveGameLite_MM7>);
        } catch (const std::exception &) {
            // A slot that loads from neither file still lists the first header that reads.
            bool listed = false;
            for (const std::string &path : {primary, primary + ".bak"}) {
                try {
                    if (!listed && (path == primary || nativeRoot) && ufs->exists(path)) {
                        deserialize(ufs->read(path), &save, tags::via<SaveGameLite_MM7>);
                        listed = true;
                    }
                } catch (const std::exception &e) {
                    MM_WARNING("Couldn't load savegame '{}': {}", path, e.what());
                }
            }
            if (!listed)
                continue;
        }
        slot.header = save.header;

        // Show autosave & quicksave titles in the current language - the stored titles are in whatever language
        // was active when the save was made.
        if (ascii::noCaseEquals(slot.fileName, autosaveFileName)) {
            slot.header.name = localization->str(LSTR_AUTOSAVE);
        } else if (isCrashAutosaveSlot(slot.fileName)) {
            slot.header.name = crashAutosaveTitle();
        } else if (ascii::noCaseStartsWith(slot.fileName, quickSaveFileNamePrefix)) {
            slot.header.name = localization->str(LSTR_QUICKSAVE);
        }

        if (slot.header.name.empty()) // Foreign saves with blank titles - fall back to the file name.
            slot.header.name = slot.fileName.substr(0, slot.fileName.size() - 4);

        try {
            slot.thumbnail = GraphicsImage::Create(pcx::decode(save.thumbnail)); // TODO(captainurist): lazy-load.

            if (slot.thumbnail->width() == 0)
                slot.thumbnail = nullptr;
        } catch (const Exception &e) {
            MM_DEBUG("Savegame thumbnail exception: {}", e.what()); // swallow it - bad pcx thumbnail is fine
            slot.thumbnail = nullptr;
        }

        result.push_back(std::move(slot));
    }

    std::ranges::sort(result, [](const SavegameSlot &l, const SavegameSlot &r) {
        if (int result = ascii::noCaseCompare(l.header.name, r.header.name))
            return result < 0;
        return l.fileName < r.fileName;
    });
    return result;
}

/**
 * @return                          Slots to show in the save menu - a new save slot first, then the saves. Autosave,
 *                                  crash autosave & quicksaves are loadable, but shouldn't be manually saved over, so
 *                                  they are not shown.
 */
static std::vector<SavegameSlot> saveMenuSlots() {
    std::vector<SavegameSlot> result = loadMenuSlots();
    std::erase_if(result, [](const SavegameSlot &slot) {
        return !slot.refusal.empty() || ascii::noCaseEquals(slot.fileName, autosaveFileName) || isCrashAutosaveSlot(slot.fileName) ||
               ascii::noCaseStartsWith(slot.fileName, quickSaveFileNamePrefix) || isMM6AutoOrQuickSaveSlot(slot.fileName) ||
               (engine->gameTitle() == GameTitle::MM8 && isMM8LoadOnlySaveSlot(slot.fileName));
    });
    result.insert(result.begin(), SavegameSlot()); // New save slot goes first.
    return result;
}

GUIWindow_SaveLoad *saveLoadMenu() {
    assert(current_screen_type == SCREEN_SAVEGAME || current_screen_type == SCREEN_LOADGAME);
    return static_cast<GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get());
}

GUIWindow_SaveLoad::GUIWindow_SaveLoad(WindowType type, Pointi position, Sizei dimensions)
    : GUIWindow(type, position, dimensions)
{}

GUIWindow_SaveLoad::~GUIWindow_SaveLoad() {
    if (engine->gameTitle() == GameTitle::MM8 && eWindowType == WINDOW_SAVE)
        mm8::cancelRosterAdmissionCheckpoint();
    keyboardInputHandler->EndTextInput(this); // Save slots are renamed in place.
}

bool GUIWindow_SaveLoad::preselectSlot(std::string_view fileName) {
    auto pos = std::ranges::find(_slots, fileName, &SavegameSlot::fileName);
    if (pos == _slots.end())
        return false;
    _selectedSlot = pos - _slots.begin();
    _scrollPosition = std::min(_selectedSlot, std::max<int>(0, std::ssize(_slots) - saveLoadVisibleSlots()));
    return true;
}

void GUIWindow_SaveLoad::preselectMM8Slot(const std::optional<std::string> &remembered) {
    if (engine->config->gameplay.FixMM8RememberSaveSlots.value() && remembered && preselectSlot(*remembered))
        return;
    preselectSlot(engine->_lastLoadedSaveFileName);
}

void GUIWindow_SaveLoad::scrollUp() {
    _scrollPosition = std::max(0, _scrollPosition - 1);
}

void GUIWindow_SaveLoad::scrollDown() {
    if (_scrollPosition + saveLoadVisibleSlots() < std::ssize(_slots))
        ++_scrollPosition;
}

void GUIWindow_SaveLoad::scrollWithMouse(Pointi mousePos) {
    int slotCount = std::ssize(_slots);
    const int visible = saveLoadVisibleSlots();
    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    if (slotCount < visible)
        return; // Too few saves to scroll yet.
    // 216 is the scroll bar offset from the top of the dialog, 107 is its total height.
    int my = mousePos.y - frameRect.y - (mm8 ? 225 : 216);
    float fmy = static_cast<float>(my) / (mm8 ? 193.0f : 107.0f);
    int newPosition = std::round((slotCount - visible) * fmy);
    _scrollPosition = std::clamp(newPosition, 0, slotCount - visible);
    pAudioPlayer->playUISound(SOUND_StartMainChoice02);
}

/**
 * @param time                      Game time read from a save header.
 * @return                          Whether `toCivilTime` gives a calendar date for it. A damaged header can hold a
 *                                  negative time or one too large to convert.
 */
static bool hasCalendarDate(Time time) {
    return time.ticks() >= 0 && time.ticks() <= std::numeric_limits<int64_t>::max() / Duration::GAME_SECONDS_IN_REALTIME_SECOND &&
           time.toHours() / 24 <= std::numeric_limits<int>::max();
}

void GUIWindow_SaveLoad::drawSaveLoad() {
    const bool mm6 = engine->gameTitle() == GameTitle::MM6;
    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    if (hasSelectedSlot() && !selectedSlot().fileName.empty()) {
        const SavegameSlot &slot = selectedSlot();
        Recti titleRect(frameRect.x + (mm6 ? 248 : 240), (frameRect.y - assets->pFontSmallnum->GetHeight()) + 157,
                        220, assets->pFontSmallnum->GetHeight());
        if (mm8)
            titleRect = Recti(339, 153, 229, 30);
        if (!slot.refusal.empty()) {
            GUIWindow::DrawTitleText(assets->pFontSmallnum.get(), 0, 0, colorTable.White, slot.refusal, 3,
                                     Recti(frameRect.topLeft() + Pointi(324, 200), Sizei(260, 160))); // Where the preview goes.
        } else if (slot.thumbnail) {
            render->DrawQuad2D(slot.thumbnail.get(), frameRect.topLeft() + (mm8 ? Pointi(324, 200) : mm6 ? Pointi(283, 160) : Pointi(276, 171)));
        }

        if (slot.refusal.empty() || !slot.header.locationName.empty()) { // A refused save may have no readable header.
            // Draw map name
            if (const MapId map = saveSlotMapId(slot.header.locationName); map != MAP_INVALID)
                GUIWindow::DrawTitleText(assets->pFontSmallnum.get(), 0, 0, colorTable.White, pMapTable->pInfos[map].name, 3, titleRect);

            // Draw date
            if (hasCalendarDate(slot.header.playingTime)) {
                CivilTime time = slot.header.playingTime.toCivilTime();
                titleRect.y = frameRect.y + (mm8 ? 310 : mm6 ? 274 : 261);
                std::string str = fmt::format(
                    "{} {}:{:02} {}\n{} {} {}",
                    localization->dayName(time.dayOfWeek - 1),
                    time.hourAmPm,
                    time.minute,
                    localization->amPm(time.isPm),
                    time.day,
                    localization->monthName(time.month - 1),
                    time.year);
                GUIWindow::DrawTitleText(assets->pFontSmallnum.get(), 0, 0, colorTable.White, str, 3, titleRect);
            }
        }
    }

    if (keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
        keyboard_input_status = WINDOW_INPUT_NONE;
        if (keyboardInputHandler->GetTextInput().empty()) {
            // Saves need a name, keep the input open.
            keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 19, this);
        } else {
            setSelectedSlotName(keyboardInputHandler->GetTextInput());
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_SaveGame, 0, 0);
        }
    }

    if (GetCurrentMenuID() == MENU_LoadingProcInMainMenu) {
        const std::string &name = selectedSlot().header.name;
        GUIWindow::DrawText(assets->pFontSmallnum.get(),
            {assets->pFontSmallnum->AlignText_Center(186, localization->str(LSTR_LOADING)) + 25, 220}, colorTable.White,
            localization->str(LSTR_LOADING), frameRect);
        DrawTextInRect(assets->pFontSmallnum.get(),
                       {assets->pFontSmallnum->AlignText_Center(186, name) + 25, 262}, colorTable.White, name, 185, 0);
        GUIWindow::DrawText(assets->pFontSmallnum.get(),
            {assets->pFontSmallnum->AlignText_Center(186, localization->str(LSTR_PLEASE_WAIT)) + 25, 304}, colorTable.White,
            localization->str(LSTR_PLEASE_WAIT), frameRect);
    } else {
        int slotCount = std::ssize(_slots);
        int stopPos = 0;
        const int visible = saveLoadVisibleSlots();
        const int thumbTravel = mm8 ? 176 : 89;
        if (slotCount > visible) {
            stopPos = (float(_scrollPosition) / (slotCount - visible)) * thumbTravel;
            if (_scrollPosition > slotCount - visible)
                stopPos = thumbTravel;
        }
        if (engine->gameTitle() != GameTitle::MM6)
            render->DrawQuad2D(scrollstop, {(mm8 ? 283 : 216) + frameRect.x, (mm8 ? 225 : 217) + frameRect.y + stopPos});

        int slot_Y = 199;
        const int slotX = mm8 ? 78 : 27;
        for (int i = _scrollPosition; i < std::min(slotCount, _scrollPosition + visible); ++i) {
            if (mm8)
                slot_Y = mm8SaveSlotRows[i - _scrollPosition];
            bool isNewSaveSlot = _slots[i].fileName.empty();
            if (keyboard_input_status != WINDOW_INPUT_IN_PROGRESS || i != _selectedSlot) {
                const Color color = i == _selectedSlot ? colorTable.LaserLemon : !_slots[i].refusal.empty() ? colorTable.Gray : colorTable.White;
                DrawTextInRect(assets->pFontSmallnum.get(), {slotX, slot_Y}, color,
                               isNewSaveSlot ? localization->str(LSTR_NEW_SAVE) : _slots[i].header.name, 185, 0);
            } else {
                GUIWindow::DrawFlashingInputCursor(DrawTextInRect(assets->pFontSmallnum.get(), {slotX, slot_Y},
                    colorTable.LaserLemon, keyboardInputHandler->GetTextInput(), 175, 1) + slotX, slot_Y, assets->pFontSmallnum.get(), frameRect);
            }
            slot_Y += 21;
        }
    }
}

void GUIWindow_SaveLoad::createMM6Buttons(std::string_view idPrefix, std::string_view actionId) {
    for (int i = 0; i < 7; i++)
        CreateButton(fmt::format("{}_Slot{}", idPrefix, i), {21, 198 + 20 * i}, {190, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, i);

    auto button = [this](std::string_view id, const Recti &rect, UIMessageType msg, std::string_view pressed) {
        return CreateButton(std::string(id), rect.topLeft(), {rect.w - 1, rect.h - 1}, BUTTON_TYPE_NORMAL, 0, msg, 0, INPUT_ACTION_INVALID, "",
                            {assets->getIcon(pressed)});
    };
    pBtnLoadSlot = button(actionId, mm6SaveLoadActionRect, UIMSG_SaveLoadBtn, "check_p");
    pBtnCancel = button(fmt::format("{}_Cancel", idPrefix), mm6SaveLoadCancelRect, UIMSG_Cancel, "x_d");
    pBtnArrowUp = button(fmt::format("{}_Up", idPrefix), mm6SaveLoadUpRect, UIMSG_ArrowUp, "sarr1_pr");
    pBtnDownArrow = button(fmt::format("{}_Down", idPrefix), mm6SaveLoadDownRect, UIMSG_DownArrow, "sarr2_pr");
}


void GUIWindow_SaveLoad::createMM8Buttons(std::string_view prefix, std::string_view action, bool saving) {
    for (size_t i = 0; i < mm8SaveSlotRows.size(); ++i)
        CreateButton(fmt::format("{}_Slot{}", prefix, i), {77, mm8SaveSlotRows[i]}, {190, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, i);
    saveload_ui_ls_saved = assets->getLocalizedIcon(saving ? "bt_saveD" : "bt_loadD");
    saveload_ui_x_d = assets->getLocalizedIcon("bt_cnclD");
    ui_ar_up_dn = assets->getIcon("AR_UP_DN");
    ui_ar_dn_dn = assets->getIcon("AR_DN_DN");
    scrollstop = assets->getIcon("but_thum");
    pBtnLoadSlot = CreateButton(std::string(action), {345, 384}, {105, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadBtn, 0,
        INPUT_ACTION_INVALID, "", {saveload_ui_ls_saved, assets->getLocalizedIcon(saving ? "bt_saveU" : "bt_loadU"),
                                   assets->getLocalizedIcon(saving ? "bt_saveH" : "bt_loadH")});
    pBtnCancel = CreateButton(fmt::format("{}_Cancel", prefix), {459, 384}, {105, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_Cancel, 0,
        INPUT_ACTION_INVALID, "", {saveload_ui_x_d, assets->getLocalizedIcon("bt_cnclU"), assets->getLocalizedIcon("bt_cnclH")});
    pBtnArrowUp = CreateButton(fmt::format("{}_Up", prefix), {283, 208}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ArrowUp, 0,
        INPUT_ACTION_INVALID, "", {ui_ar_up_dn, assets->getIcon("ar_up_up"), assets->getIcon("ar_up_ht")});
    pBtnDownArrow = CreateButton(fmt::format("{}_Down", prefix), {283, 418}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_DownArrow, 0,
        INPUT_ACTION_INVALID, "", {ui_ar_dn_dn, assets->getIcon("ar_dn_up"), assets->getIcon("ar_dn_ht")});
    CreateButton(fmt::format("{}_Scroll", prefix), {283, 225}, {16, 192}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadScroll, 0);
}

MapId saveSlotMapId(std::string_view fileName) {
    for (MapId map : pMapTable->pInfos.indices())
        if (ascii::noCaseEquals(pMapTable->pInfos[map].fileName, fileName))
            return map;
    return MAP_INVALID;
}

Pointi saveLoadPressedPosition(const GUIButton *button, Pointi mm7Position) {
    return engine->gameTitle() != GameTitle::MM7 ? button->rect.topLeft() : mm7Position;
}

GUIWindow_Save::GUIWindow_Save() : GUIWindow_SaveLoad(WINDOW_SAVE, {0, 0}, render->GetRenderDimensions()) {
    if (engine->gameTitle() == GameTitle::MM8) {
        frameRect = Recti(0, 0, 640, 480);
        _slots = saveMenuSlots();
        preselectMM8Slot(engine->_mm8SaveMenuSelections.save);
        createMM8Buttons("SaveMenu", "SaveMenu_Save", true);
        return;
    }
    saveload_ui_loadsave = assets->getIcon("loadsave");
    saveload_ui_save_up = assets->getIcon("save_up");
    saveload_ui_saveu = assets->getIcon("LS_saveU");
    saveload_ui_x_u = assets->getIcon("x_u");

    _slots = saveMenuSlots(); // New save slot is shown first.

    // Pre-select the currently loaded save, so that just clicking the save button saves over it. There might be
    // none, e.g. when playing a new game - then the new save slot stays selected.
    preselectSlot(engine->_lastLoadedSaveFileName);

    saveload_ui_x_d = assets->getIcon("x_d");
    saveload_ui_ls_saved = assets->getIcon("LS_saveD");
    ui_ar_up_dn = assets->getIcon("ar_up_dn");
    ui_ar_dn_dn = assets->getIcon("ar_dn_dn");

    scrollstop = assets->getIcon("con_x");

    if (engine->gameTitle() == GameTitle::MM6) {
        createMM6Buttons("SaveMenu", "SaveMenu_Save");
        return;
    }

    CreateButton("SaveMenu_Slot0", {21, 198}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 0);
    CreateButton("SaveMenu_Slot1", {21, 218}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 1);
    CreateButton("SaveMenu_Slot2", {21, 238}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 2);
    CreateButton("SaveMenu_Slot3", {21, 258}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 3);
    CreateButton("SaveMenu_Slot4", {21, 278}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 4);
    CreateButton("SaveMenu_Slot5", {21, 298}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 5);
    CreateButton("SaveMenu_Slot6", {21, 318}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 6);

    pBtnLoadSlot = CreateButton("SaveMenu_Save", {241, 302}, {105, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadBtn, 0, INPUT_ACTION_INVALID, "", {saveload_ui_ls_saved});
    pBtnCancel = CreateButton({350, 302}, {105, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_Cancel, 0, INPUT_ACTION_INVALID, "", {saveload_ui_x_d});
    pBtnArrowUp = CreateButton({215, 199}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ArrowUp, 0, INPUT_ACTION_INVALID, "", {ui_ar_up_dn});
    pBtnDownArrow = CreateButton({215, 323}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_DownArrow, 0, INPUT_ACTION_INVALID, "", {ui_ar_dn_dn});

    CreateButton({215, 216}, {17, 107}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadScroll, 0);
}

void GUIWindow_Save::Update() {
    if (engine->gameTitle() == GameTitle::MM8) {
        drawMM8SaveLoadPanel(true);
        drawSaveLoad();
        if (const auto count = mm8::pendingRosterAdmissionCount())
            DrawText(assets->pFontArrus.get(), {64, 72}, colorTable.White,
                fmt::format("Add {} selected recruit(s): choose a campaign checkpoint. Cancel leaves the roster unchanged.", count), frameRect);
        return;
    }
    if (GetCurrentMenuID() != MENU_SAVELOAD && GetCurrentMenuID() != MENU_LoadingProcInMainMenu) {
        render->DrawQuad2D(saveload_ui_loadsave, {8, 8});
        if (engine->gameTitle() == GameTitle::MM6) {
            render->DrawQuad2D(saveload_ui_save_up, mm6SaveLoadHeaderPosition);
        } else {
            render->DrawQuad2D(saveload_ui_saveu, {241, 302});
            render->DrawQuad2D(saveload_ui_save_up, {18, 139});
            render->DrawQuad2D(saveload_ui_x_u, {351, 302});
        }
    }
    drawSaveLoad();
}

void GUIWindow_Save::slotClicked(int slotIndex, bool isDoubleClick) {
    if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS)
        keyboardInputHandler->EndTextInput();
    int slot = _scrollPosition + slotIndex;
    if (slot >= std::ssize(_slots))
        return; // Clicked below the last slot.
    _selectedSlot = slot;
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8RememberSaveSlots.value())
        engine->_mm8SaveMenuSelections.save = selectedSlot().fileName;
    if (isDoubleClick) {
        keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 19, this);
        if (!selectedSlot().fileName.empty())
            keyboardInputHandler->SetTextInput(selectedSlot().header.name);
    }
}

GUIWindow_Load::GUIWindow_Load(bool ingame) : GUIWindow_SaveLoad(WINDOW_LOAD, {0, 0}, {0, 0}) {
    current_screen_type = SCREEN_LOADGAME;
    if (engine->gameTitle() == GameTitle::MM8) {
        frameRect = Recti(0, 0, 640, 480);
        _slots = loadMenuSlots(true);
        preselectMM8Slot(engine->_mm8SaveMenuSelections.load);
        createMM8Buttons("LoadMenu", "LoadMenu_Load", false);
        return;
    }

    saveload_ui_loadsave = assets->getIcon("loadsave");
    saveload_ui_load_up = assets->getIcon("load_up");
    saveload_ui_loadu = assets->getIcon("LS_loadU");
    saveload_ui_x_u = assets->getIcon("x_u");

    main_menu_background = nullptr;
    if (!ingame) {
        main_menu_background = assets->getIcon("lsave640.pcx");
        render->DrawQuad2D(main_menu_background, {0, 0});
    } else {
        render->DrawQuad2D(saveload_ui_loadsave, {8, 8});
        if (engine->gameTitle() == GameTitle::MM6) {
            render->DrawQuad2D(saveload_ui_load_up, mm6SaveLoadHeaderPosition);
        } else {
            render->DrawQuad2D(saveload_ui_loadu, {241, 302});
            render->DrawQuad2D(saveload_ui_load_up, {18, 139});
            render->DrawQuad2D(saveload_ui_x_u, {351, 302});
        }
    }

    this->frameRect = Recti(saveload_dlg_xs[ingame ? 1 : 0], saveload_dlg_ys[ingame ? 1 : 0],
                            saveload_dlg_zs[ingame ? 1 : 0], saveload_dlg_ws[ingame ? 1 : 0]);

    DrawText(assets->pFontSmallnum.get(), {25, 199}, colorTable.White, localization->str(LSTR_READING), this->frameRect);
    render->Present();

    _slots = loadMenuSlots(true);

    // Pre-select the last loaded save.
    preselectSlot(engine->_lastLoadedSaveFileName);

    saveload_ui_x_d = assets->getIcon("x_d");
    saveload_ui_ls_saved = assets->getIcon("LS_loadD");
    ui_ar_up_dn = assets->getIcon("AR_UP_DN");
    ui_ar_dn_dn = assets->getIcon("AR_DN_DN");

    scrollstop = assets->getIcon("con_x");

    if (engine->gameTitle() == GameTitle::MM6) {
        createMM6Buttons("LoadMenu", "LoadMenu_Load");
        return;
    }

    CreateButton("LoadMenu_Slot0", {21, 198}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 0);
    CreateButton("LoadMenu_Slot1", {21, 219}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 1);
    CreateButton("LoadMenu_Slot2", {21, 240}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 2);
    CreateButton("LoadMenu_Slot3", {21, 261}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 3);
    CreateButton("LoadMenu_Slot4", {21, 282}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 4);
    CreateButton("LoadMenu_Slot5", {21, 303}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 5);
    CreateButton("LoadMenu_Slot6", {21, 324}, {191, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectLoadSlot, 6);

    pBtnLoadSlot = CreateButton("LoadMenu_Load", {241, 302}, {105, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadBtn, 0, INPUT_ACTION_INVALID, "", {saveload_ui_ls_saved});
    pBtnCancel = CreateButton({350, 302}, {105, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_Cancel, 0, INPUT_ACTION_INVALID, "", {saveload_ui_x_d});
    pBtnArrowUp = CreateButton({215, 199}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ArrowUp, 0, INPUT_ACTION_INVALID, "", {ui_ar_up_dn});
    pBtnDownArrow = CreateButton({215, 323}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_DownArrow, 0, INPUT_ACTION_INVALID, "", {ui_ar_dn_dn});

    CreateButton("LoadMenu_Scroll", {215, 216}, {17, 107}, BUTTON_TYPE_NORMAL, 0, UIMSG_SaveLoadScroll, 0);
}

void GUIWindow_Load::Update() {
    if (engine->gameTitle() == GameTitle::MM8) {
        drawMM8SaveLoadPanel(false);
        drawSaveLoad();
        return;
    }
    if (main_menu_background != nullptr) {
        render->DrawQuad2D(main_menu_background, {0, 0});
    }
    if (GetCurrentMenuID() != MENU_SAVELOAD && GetCurrentMenuID() != MENU_LoadingProcInMainMenu) {
        render->DrawQuad2D(saveload_ui_loadsave, {8, 8});
        if (engine->gameTitle() == GameTitle::MM6) {
            render->DrawQuad2D(saveload_ui_load_up, mm6SaveLoadHeaderPosition);
        } else {
            render->DrawQuad2D(saveload_ui_loadu, {241, 302});
            render->DrawQuad2D(saveload_ui_load_up, {18, 139});
            render->DrawQuad2D(saveload_ui_x_u, {351, 302});
        }
    }
    drawSaveLoad();
}

void GUIWindow_Load::slotClicked(int slotIndex, bool isDoubleClick) {
    if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS)
        keyboardInputHandler->EndTextInput();
    int slot = _scrollPosition + slotIndex;
    if (slot >= std::ssize(_slots))
        return; // Clicked below the last save.
    _selectedSlot = slot;
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8RememberSaveSlots.value())
        engine->_mm8SaveMenuSelections.load = selectedSlot().fileName;
    if (isDoubleClick)
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_LoadGame, 0, 0);
}

void GUIWindow_Load::loadButtonPressed() {
    new OnSaveLoad(saveLoadPressedPosition(pBtnLoadSlot, {frameRect.x + 241, frameRect.y + 302}), {61, 28}, pBtnLoadSlot);
}

void GUIWindow_Load::downArrowPressed() {
    scrollDown();
    new OnButtonClick(saveLoadPressedPosition(pBtnDownArrow, {frameRect.x + 215, frameRect.y + 323}), {0, 0}, pBtnDownArrow);
}

void GUIWindow_Load::upArrowPressed() {
    scrollUp();
    new OnButtonClick(saveLoadPressedPosition(pBtnArrowUp, {frameRect.x + 215, frameRect.y + 197}), {0, 0}, pBtnArrowUp);
}

void GUIWindow_Load::cancelButtonPressed() {
    new OnCancel3(saveLoadPressedPosition(pBtnCancel, {frameRect.x + 350, frameRect.y + 302}), {61, 28}, pBtnCancel);
}

void GUIWindow_Load::quickLoad() {
    auto pos = std::ranges::find(_slots, getCurrentQuickSave(), &SavegameSlot::fileName);
    if (pos != _slots.end()) {
        pAudioPlayer->playUISound(SOUND_StartMainChoice02);
        _selectedSlot = pos - _slots.begin();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_LoadGame, 0, 0);
    } else {
        MM_ERROR("QuickLoadGame:: No quick save could be found!");
        pAudioPlayer->playUISound(SOUND_error);
    }
}
