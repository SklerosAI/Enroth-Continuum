#include "GUI/UI/MM8Storage.h"

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MM8/MM8Storage.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "GUI/GUIButton.h"

namespace {
constexpr size_t pageSize = 8;
// Never recycle a queued message's token, including after the window is closed and reopened.
int nextToken = 1;

std::string labelFor(const Item &item) {
    std::string label = item.GetDisplayName();
    GUIFont *font = assets->pFontLucida.get();
    if (font->GetLineWidth(label) > 256) {
        while (!label.empty() && font->GetLineWidth(label + "...") > 256)
            label.pop_back();
        label += "...";
    }
    return label;
}

void drawButton(Recti rect, std::string_view label) {
    render->FillRect(rect, colorTable.Tacha);
    render->FillRect({rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, colorTable.Cioccolato);
    GUIWindow::DrawText(assets->pFontLucida.get(), {6, 4}, colorTable.PaleCanary, label, rect);
}
} // namespace

GUIWindow_MM8Storage::GUIWindow_MM8Storage()
    : GUIWindow(WINDOW_MM8_STORAGE, {0, 0}, render->GetRenderDimensions()) {
    _session = mm8SessionBackingGeneration();
    _name = "No selected character";
    if (pParty && pParty->hasActiveCharacter()) {
        _recipient = pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())).instanceId;
        _name = pParty->activeCharacter().name;
    }
    _revision = pParty ? pParty->mm8StorageRevision : 0;
    rebuild();
}

bool GUIWindow_MM8Storage::currentSource() const {
    if (engine->gameTitle() != GameTitle::MM8 || !mm8::mods::storageEnabled(GameTitle::MM8) || !pParty ||
        pParty->pCharacters.gameTitle() != GameTitle::MM8 || _session != mm8SessionBackingGeneration() ||
        _revision != pParty->mm8StorageRevision)
        return false;
    if (!pParty->hasActiveCharacter())
        return _recipient.empty();
    return !_recipient.empty() &&
        _recipient == pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())).instanceId;
}

void GUIWindow_MM8Storage::button(std::string id, Recti rect, std::string label, Action action, size_t index) {
    if (nextToken == std::numeric_limits<int>::max()) {
        _status = "Storage input limit reached. Restart the game safely.";
        return;
    }
    const int token = nextToken++;
    _controls.push_back({token, action, index});
    CreateButton(std::move(id), rect.topLeft(), rect.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_MM8StorageControl, token,
                 INPUT_ACTION_INVALID, label);
}

void GUIWindow_MM8Storage::rebuild() {
    DeleteButtons();
    _controls.clear();
    _inventory.clear();
    _stash.clear();
    _held.reset();
    CreateButton("MM8Storage_Back", {476, 438}, {132, 28}, BUTTON_TYPE_NORMAL, 0,
                 UIMSG_OpenMM7SessionMods, 0, INPUT_ACTION_INVALID, "Back");
    if (!currentSource()) {
        _status = "Storage changed. Close and reopen for the current character.";
        return;
    }
    if (pParty->hasActiveCharacter()) {
        for (auto entry : pParty->activeCharacter().inventory.entries()) {
            if (entry.zone() != INVENTORY_ZONE_GRID)
                continue;
            _inventory.push_back({entry.index(), captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId)), labelFor(*entry)});
        }
    }
    for (const auto &record : pParty->mm8Storage) {
        Item item;
        applyMM8ItemFields(record, mm8::liveItemDefinition(static_cast<ItemId>(record.rawDword(MM8ItemDword::NUMBER))), &item);
        _stash.push_back({0, record, labelFor(item)});
    }
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        _held = captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId));
        button("MM8Storage_DepositHeld", {32, 404, 280, 28}, "Deposit held item", Action::Held);
    }
    _inventoryPage = std::min(_inventoryPage, _inventory.empty() ? size_t(0) : (_inventory.size() - 1) / pageSize);
    _stashPage = std::min(_stashPage, _stash.empty() ? size_t(0) : (_stash.size() - 1) / pageSize);
    for (size_t row = 0; row < pageSize; ++row) {
        const size_t left = _inventoryPage * pageSize + row;
        const size_t right = _stashPage * pageSize + row;
        if (left < _inventory.size())
            button("MM8Storage_DepositRow" + std::to_string(row), {32, 126 + int(row) * 29, 280, 27}, _inventory[left].label, Action::Deposit, left);
        if (right < _stash.size())
            button("MM8Storage_WithdrawRow" + std::to_string(row), {328, 126 + int(row) * 29, 280, 27}, _stash[right].label, Action::Withdraw, right);
    }
    if (_inventoryPage)
        button("MM8Storage_InventoryPrevious", {32, 364, 132, 27}, "Previous", Action::InventoryPrevious);
    if ((_inventoryPage + 1) * pageSize < _inventory.size())
        button("MM8Storage_InventoryNext", {180, 364, 132, 27}, "Next", Action::InventoryNext);
    if (_stashPage)
        button("MM8Storage_StashPrevious", {328, 364, 132, 27}, "Previous", Action::StashPrevious);
    if ((_stashPage + 1) * pageSize < _stash.size())
        button("MM8Storage_StashNext", {476, 364, 132, 27}, "Next", Action::StashNext);
}

void GUIWindow_MM8Storage::handleInput(int token) {
    const auto found = std::ranges::find(_controls, token, &Control::token);
    if (found == _controls.end()) {
        _status = "That storage selection expired. Select a current row.";
        return;
    }
    if (!currentSource()) {
        _status = "Storage or character changed. Close and reopen storage.";
        return;
    }
    const Control control = *found;
    bool accepted = false;
    switch (control.action) {
    case Action::Deposit: {
        const Row &row = _inventory.at(control.index);
        accepted = mm8::depositInventoryStorageItem(pParty, row.physicalRecord, _recipient, row.raw, _session, _revision);
        break;
    }
    case Action::Withdraw:
        accepted = control.index < pParty->mm8Storage.size() && pParty->mm8Storage[control.index] == _stash.at(control.index).raw &&
            mm8::withdrawStorageItem(pParty, control.index, _session, _revision);
        break;
    case Action::Held:
        accepted = _held && pParty->pPickedItem.itemId != ITEM_NULL &&
            *_held == captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId)) &&
            mm8::depositHeldStorageItem(pParty, _session, _revision);
        break;
    case Action::InventoryPrevious: --_inventoryPage; rebuild(); return;
    case Action::InventoryNext: ++_inventoryPage; rebuild(); return;
    case Action::StashPrevious: --_stashPage; rebuild(); return;
    case Action::StashNext: ++_stashPage; rebuild(); return;
    }
    if (!accepted) {
        _status = "Transfer refused. Check free backpack space, held item and character.";
        return;
    }
    _revision = pParty->mm8StorageRevision;
    _status = control.action == Action::Withdraw ? "Item withdrawn to backpack." : "Item deposited in storage.";
    rebuild();
}

void GUIWindow_MM8Storage::Update() {
    render->FillRect({0, 0, 640, 480}, colorTable.Tacha);
    render->FillRect({12, 12, 616, 456}, colorTable.Cioccolato);
    DrawTitleText(assets->pFontArrus.get(), 0, 24, colorTable.PaleCanary, "Item storage", 0, frameRect);
    DrawText(assets->pFontLucida.get(), {32, 62}, colorTable.White, "Character: " + _name, frameRect);
    DrawText(assets->pFontLucida.get(), {32, 84}, colorTable.PaleCanary, _status, frameRect);
    DrawText(assets->pFontLucida.get(), {32, 106}, colorTable.White, "Backpack - click to deposit", frameRect);
    DrawText(assets->pFontLucida.get(), {328, 106}, colorTable.White, "Storage - click to withdraw", frameRect);
    for (GUIButton *control : vButtons)
        drawButton(control->rect, control->label);
    DrawText(assets->pFontLucida.get(), {328, 404}, colorTable.White,
             "Stored: " + std::to_string(_stash.size()) + " / " + std::to_string(mm8::maximumStorageItems), frameRect);
    DrawText(assets->pFontLucida.get(), {32, 442}, colorTable.White, "Back closes without transferring an item.", frameRect);
}
