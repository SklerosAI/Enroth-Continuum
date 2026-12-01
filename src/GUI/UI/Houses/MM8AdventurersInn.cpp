#include "MM8AdventurersInn.h"

#include <algorithm>
#include <array>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Hud.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

static const mm8::CustomRecruitCatalog *customRecruits() {
    return engine->_mm8SessionResources ? engine->_mm8SessionResources->view().customRecruits : nullptr;
}

static Pointi offerPosition(int row) {
    return {32 + 75 * (row % 2), 46 + 75 * (row / 2)};
}

GUIWindow_MM8AdventurersInn::GUIWindow_MM8AdventurersInn(HouseId houseId) : GUIWindow_House(houseId) {
    // The native roster screen has its own controls and all five party portraits.
    DeleteButtons();
    for (HouseNpcDesc &resident : houseNpcs)
        resident.button = nullptr;
    currentHouseNpc = -1;
    _currentDialogue = DIALOGUE_MAIN;
    rebuild();
}

bool GUIWindow_MM8AdventurersInn::isAction(DialogueId option) {
    return (static_cast<uint32_t>(option) & 0x40000000) != 0;
}

void GUIWindow_MM8AdventurersInn::rebuild() {
    // Every rendered offer has a fresh token, including across closing/reopening the Inn. A queued row or Hire
    // action cannot acquire a different identity when another action rebuilds the page first.
    static uint32_t nextGeneration = 0;
    const uint32_t generation = (++nextGeneration & 0x3fffff) << 8;
    DeleteButtons();
    _offers = mm8::availableInnRecruitOffers(*pParty, customRecruits());
    if (_page * 8 >= _offers.size())
        _page = _offers.empty() ? 0 : (_offers.size() - 1) / 8;
    if (_selected && !std::ranges::contains(_offers, *_selected))
        _selected.reset();
    pBtn_ExitCancel = CreateButton("MM8Inn_Exit", {520, 450}, {100, 24}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_BUILDING));
    constexpr std::array<InputAction, 5> actions = {INPUT_ACTION_SELECT_CHAR_1, INPUT_ACTION_SELECT_CHAR_2,
        INPUT_ACTION_SELECT_CHAR_3, INPUT_ACTION_SELECT_CHAR_4, INPUT_ACTION_SELECT_CHAR_5};
    for (int slot = 0; slot < static_cast<int>(pParty->pCharacters.size()); ++slot)
        CreateButton(fmt::format("Game_Character{}", slot + 1), mm8HudPortraitPosition(slot), mm8HudPortraitHitSize,
            BUTTON_TYPE_CHARACTER, 94, UIMSG_SelectCharacter, slot, actions[slot]);
    auto action = [&](std::string id, Pointi position, Sizei size, DialogueId dialogue, const std::string &label) {
        CreateButton(id, position, size, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectProprietorDialogueOption,
            0x40000000 | generation | std::to_underlying(dialogue), INPUT_ACTION_INVALID, label);
    };
    for (size_t row = 0; row < 8 && _page * 8 + row < _offers.size(); ++row) {
        const Character &member = pParty->pCharacters.rosterAt(_offers[_page * 8 + row].binding.rosterIndex);
        action(fmt::format("MM8Inn_Offer{}", row + 1), offerPosition(row), {70, 72},
            static_cast<DialogueId>(std::to_underlying(DIALOGUE_MM8_INN_SELECT_1) + row), member.name);
    }
    if (_page)
        action("MM8Inn_Previous", {32, 350}, {65, 20}, DIALOGUE_MM8_INN_PREVIOUS, "<");
    if ((_page + 1) * 8 < _offers.size())
        action("MM8Inn_Next", {107, 350}, {65, 20}, DIALOGUE_MM8_INN_NEXT, ">");
    if (_selected)
        action("MM8Inn_Hire", {520, 380}, {100, 25}, DIALOGUE_MM8_INN_HIRE, localization->str(LSTR_HIRE));
    const auto active = pParty->hasActiveCharacter() ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), customRecruits()) : std::nullopt;
    _displayedActive = active;
    if (_dismissConfirmation != active)
        _dismissConfirmation.reset();
    // Native 0x4CCA26 protects occupied slot one, rather than the roster-zero identity.
    if (active && pParty->activeCharacterIndex() > 0 && pParty->pCharacters.size() > 1)
        action("MM8Inn_Dismiss", {200, 340}, {280, 24}, DIALOGUE_MM8_INN_DISMISS,
            _dismissConfirmation ? localization->str(static_cast<LstrId>(704)) :
            localization->format(LSTR_DISMISS_S, pParty->activeCharacter().name));
}

void GUIWindow_MM8AdventurersInn::reloadPortraits() {
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

void GUIWindow_MM8AdventurersInn::selectOption(DialogueId option) {
    if (current_screen_type != SCREEN_HOUSE || window_SpeakInHouse.get() != this)
        return;
    // Only an actual currently displayed action can submit a delayed UI message.
    if (!std::ranges::any_of(vButtons, [option](const GUIButton *button) {
        return button->msg == UIMSG_SelectProprietorDialogueOption && button->msg_param == std::to_underlying(option);
    }))
        return;
    option = static_cast<DialogueId>(std::to_underlying(option) & 0xff);
    if (option >= DIALOGUE_MM8_INN_SELECT_1 && option <= DIALOGUE_MM8_INN_SELECT_8) {
        const size_t row = std::to_underlying(option) - std::to_underlying(DIALOGUE_MM8_INN_SELECT_1);
        const auto live = mm8::availableInnRecruitOffers(*pParty, customRecruits());
        if (_page * 8 + row < _offers.size()) {
            const auto selected = std::ranges::find(live, _offers[_page * 8 + row]);
            if (selected != live.end())
                _selected = *selected;
        }
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_PREVIOUS || option == DIALOGUE_MM8_INN_NEXT) {
        if (option == DIALOGUE_MM8_INN_PREVIOUS && _page)
            --_page;
        else if (option == DIALOGUE_MM8_INN_NEXT && (_page + 1) * 8 < _offers.size())
            ++_page;
        _selected.reset();
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_HIRE && _selected) {
        const auto result = mm8::recruitRosterCharacter(*pParty, *_selected, mm8::RosterActionPolicy::ROSTER_ACTION_INN, customRecruits());
        if (result == mm8::RosterActionResult::ROSTER_ACTION_JOINED) {
            reloadPortraits();
            _selected.reset();
        } else if (result == mm8::RosterActionResult::ROSTER_ACTION_FULL || result == mm8::RosterActionResult::ROSTER_ACTION_TURN_BASED) {
            if (_selected->binding.rosterIndex < 50)
                engine->_statusBar->setEvent(pNPCTopics[198 + 2 * _selected->binding.rosterIndex].pText);
            else
                engine->_statusBar->setEvent(result == mm8::RosterActionResult::ROSTER_ACTION_FULL ?
                    "Your party is full." : "Recruitment is unavailable during turn-based combat.");
        } else if (result == mm8::RosterActionResult::ROSTER_ACTION_NOT_ENOUGH_GOLD) {
            engine->_statusBar->setEvent(localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
        }
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_DISMISS && pParty->hasActiveCharacter()) {
        const auto active = mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), customRecruits());
        if (active && active == _dismissConfirmation) {
            if (mm8::dismissRosterMember(*pParty, *active, mm8::RosterActionPolicy::ROSTER_ACTION_INN, customRecruits()) ==
                mm8::RosterActionResult::ROSTER_ACTION_DISMISSED)
                reloadPortraits();
            _dismissConfirmation.reset();
        } else {
            _dismissConfirmation = active;
        }
    }
    rebuild();
}

bool GUIWindow_MM8AdventurersInn::goBack() {
    if (_dismissConfirmation) {
        _dismissConfirmation.reset();
        rebuild();
        return true;
    }
    return false;
}

void GUIWindow_MM8AdventurersInn::Update() {
    const auto active = pParty->hasActiveCharacter() ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), customRecruits()) : std::nullopt;
    if (_displayedActive != active)
        rebuild();
    GraphicsImage *background = assets->getIcon("rost_bg");
    // The native roster panel is 460x344. Align its cards below the MM8 top bar and extend its stone surface
    // across the wider MM8 viewport, including the selected-character preview on the right.
    render->DrawQuad2D(background, {190, 30, 240, 280}, mm8HudViewport);
    render->DrawQuad2D(background, {0, 23});
    drawMM8Hud();
    for (size_t row = 0; row < 8 && _page * 8 + row < _offers.size(); ++row) {
        const Character &member = pParty->pCharacters.rosterAt(_offers[_page * 8 + row].binding.rosterIndex);
        render->DrawQuad2D(assets->getIcon(fmt::format("npc29{:02}", member.uCurrentFace)), offerPosition(row));
    }
    if (_selected) {
        const Character &member = pParty->pCharacters.rosterAt(_selected->binding.rosterIndex);
        GraphicsImage *portrait = assets->getIcon(fmt::format("npc29{:02}", member.uCurrentFace));
        render->DrawQuad2D(portrait, {0, 0, portrait->width(), portrait->height()}, {486, 56, 126, 146});
        DrawText(assets->pFontArrus.get(), {200, 50}, colorTable.White, member.name, frameRect);
        DrawText(assets->pFontArrus.get(), {200, 80}, colorTable.White,
            localization->expand(localization->className(member.classType)), frameRect);
        DrawText(assets->pFontArrus.get(), {200, 110}, colorTable.White,
            fmt::format("{}: {}\n{}: {}\n{}: {}", localization->str(LSTR_LEVEL), member.GetActualLevel(),
                localization->str(LSTR_HIT_POINTS), member.health, localization->str(LSTR_SPELL_POINTS), member.mana), frameRect);
        if (_selected->binding.rosterIndex >= 50 && customRecruits()) {
            const auto definition = customRecruits()->findDefinition(_selected->binding.definitionId);
            if (definition && !pParty->pCharacters.mm8FirstHirePaid(_selected->binding.rosterIndex))
                DrawText(assets->pFontArrus.get(), {200, 185}, colorTable.White,
                    fmt::format("Hiring fee: {} gold", definition->hireCost), frameRect);
        }
    }
    render->DrawQuad2D(assets->getLocalizedIcon("but24u"), {520, 450});
    if (_selected)
        render->DrawQuad2D(assets->getLocalizedIcon("but25u"), {520, 380});
    for (GUIButton *button : vButtons)
        if (button->msg == UIMSG_SelectProprietorDialogueOption &&
            (button->msg_param & 0xff) != std::to_underlying(DIALOGUE_MM8_INN_HIRE) &&
            ((button->msg_param & 0xff) < std::to_underlying(DIALOGUE_MM8_INN_SELECT_1) ||
             (button->msg_param & 0xff) > std::to_underlying(DIALOGUE_MM8_INN_SELECT_8)))
            button->DrawLabel(button->label, assets->pFontArrus.get(), colorTable.White);
}
