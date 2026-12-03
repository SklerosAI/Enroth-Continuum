#include "MM8AdventurersInn.h"

#include <algorithm>
#include <array>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Utility/Exception.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Hud.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

std::string mm8NativeInnBustName(int face) {
    if (face < 0 || face >= mm8::kPortraitCount)
        throw Exception("MM8 Inn bust requires a valid native face");
    // MM8-Rel.exe 0x4CAC8B..0x4CAC99 increments the stored face before formatting npc29%02d.
    return fmt::format("npc29{:02}", face + 1);
}

static const mm8::CustomRecruitCatalog *customRecruits() {
    return engine->_mm8SessionResources ? engine->_mm8SessionResources->view().customRecruits : nullptr;
}

static Pointi offerPosition(int row) {
    return {32 + 75 * (row % 2), 46 + 75 * (row / 2)};
}

static void drawPreviewText(GUIFont *font, std::string_view text, Recti bounds, Recti window) {
    // Pack-authored names/descriptions are prose here, never GUI caret-position or color commands.
    std::string plain(text);
    for (char &c : plain)
        if (c == '\r')
            c = '\n';
        else if (static_cast<unsigned char>(c) < 32 && c != '\n')
            c = ' ';
    const int lineStep = std::max(1, font->GetHeight() - 3);
    const int maxLines = bounds.h < font->GetHeight() ? 0 : 1 + (bounds.h - font->GetHeight()) / lineStep;
    if (!maxLines)
        return;
    std::istringstream wrapped(font->WrapText(plain, bounds.w, 0));
    std::vector<std::string> lines;
    for (std::string line; lines.size() <= static_cast<size_t>(maxLines) && std::getline(wrapped, line);)
        lines.push_back(std::move(line));
    if (lines.size() > static_cast<size_t>(maxLines)) {
        lines.resize(maxLines);
        std::string &last = lines.back();
        while (!last.empty() && font->GetLineWidth(last + "...") > bounds.w)
            last.pop_back();
        last += "...";
    }
    for (size_t index = 0; index < lines.size(); ++index)
        GUIWindow::DrawText(font, bounds.topLeft() + Pointi(0, static_cast<int>(index) * lineStep), colorTable.White,
            lines[index], window, window.y + bounds.y + bounds.h);
}

void GUIWindow_MM8AdventurersInn::drawConfiguredPreview(const mm8::CustomRecruitDefinition &definition) {
    std::string className = "Class unavailable";
    std::string description = "Required class rules are unavailable.";
    const auto *forms = engine->_mm8SessionResources ? engine->_mm8SessionResources->view().classForms : nullptr;
    if (forms) {
        const auto native = mm8::nativeClass(definition.classType);
        if (native) {
            try {
                const auto &rules = forms->resolve(*native, definition.classForm).rules;
                className = rules.name;
                description = rules.description;
            } catch (const Exception &) {
                // A stale/missing registered provider is never permission to display its native shadow instead.
            }
        }
    } else if (!definition.classForm && mm8::nativeClass(definition.classType)) {
        // Legacy native-only resource fixtures can omit the catalog entirely.
        className = localization->className(definition.classType);
        description = localization->classDescription(definition.classType);
    }
    drawPreviewText(assets->pFontArrus.get(), definition.name, {200, 144, 228, 24}, frameRect);
    drawPreviewText(assets->pFontArrus.get(), className, {200, 168, 228, 36}, frameRect);
    drawPreviewText(assets->pFontArrus.get(), description, {200, 208, 228, 72}, frameRect);
    drawPreviewText(assets->pFontArrus.get(), fmt::format("Level {} | Born {}\nHiring fee: {} gold",
        definition.level, definition.birthYear, definition.hireCost), {200, 294, 228, 38}, frameRect);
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

GUIWindow_MM8AdventurersInn::~GUIWindow_MM8AdventurersInn() {
    mm8::cancelRosterAdmissionFromInn(this);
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
    _newOffers.clear();
    if (const auto *catalog = customRecruits())
        for (const auto &instance : catalog->instances())
            if (!pParty->pCharacters.mm8RosterForInstance(instance.instanceId))
                _newOffers.push_back(instance);
    std::erase_if(_selectedAdmissions, [&](const auto &id) {
        return std::ranges::find(_newOffers, id, &mm8::CustomRecruitInstance::instanceId) == _newOffers.end();
    });
    const size_t count = _admissionMode ? _newOffers.size() : _offers.size();
    if (_page * 8 >= count)
        _page = count == 0 ? 0 : (count - 1) / 8;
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
    for (size_t row = 0; row < 8 && _page * 8 + row < count; ++row) {
        const auto dialogue = static_cast<DialogueId>(std::to_underlying(DIALOGUE_MM8_INN_SELECT_1) + row);
        if (_admissionMode) {
            const auto &instance = _newOffers[_page * 8 + row];
            const auto definition = customRecruits()->findDefinition(instance.definitionId);
            action(fmt::format("MM8Inn_ConfiguredOffer{}", row + 1), offerPosition(row), {70, 72}, dialogue,
                fmt::format("{} [{}]", definition->name, instance.instanceId));
        } else {
            const Character &member = pParty->pCharacters.rosterAt(_offers[_page * 8 + row].binding.rosterIndex);
            action(fmt::format("MM8Inn_Offer{}", row + 1), offerPosition(row), {70, 72}, dialogue, member.name);
        }
    }
    if (_page)
        action("MM8Inn_Previous", {32, 350}, {65, 20}, DIALOGUE_MM8_INN_PREVIOUS, "<");
    if ((_page + 1) * 8 < count)
        action("MM8Inn_Next", {107, 350}, {65, 20}, DIALOGUE_MM8_INN_NEXT, ">");
    if (_admissionMode) {
        action("MM8Inn_ExistingRoster", {200, 340}, {120, 24}, DIALOGUE_MM8_INN_RETAINED, "Roster");
        if (!_selectedAdmissions.empty())
            action("MM8Inn_AddToCampaign", {328, 340}, {132, 24}, DIALOGUE_MM8_INN_ADMIT,
                fmt::format("Add {} recruit{}", _selectedAdmissions.size(), _selectedAdmissions.size() == 1 ? "" : "s"));
    } else if (!_newOffers.empty()) {
        action("MM8Inn_ConfiguredRecruits", {200, 305}, {280, 24}, DIALOGUE_MM8_INN_CONFIGURED, "New configured recruits");
    }
    if (!_admissionMode && _selected) {
        action("MM8Inn_Hire", {520, 380}, {100, 25}, DIALOGUE_MM8_INN_HIRE, localization->str(LSTR_HIRE));
        action("MM8Inn_Inspect", {200, 270}, {228, 25}, DIALOGUE_MM8_INN_INSPECT, "Inspect character");
    }
    const auto active = pParty->hasActiveCharacter() ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), customRecruits()) : std::nullopt;
    _displayedActive = active;
    if (_dismissConfirmation != active)
        _dismissConfirmation.reset();
    // Native 0x4CCA26 protects occupied slot one, rather than the roster-zero identity.
    if (!_admissionMode && active && pParty->activeCharacterIndex() > 0 && pParty->pCharacters.size() > 1)
        action("MM8Inn_Dismiss", {200, 340}, {280, 24}, DIALOGUE_MM8_INN_DISMISS,
            _dismissConfirmation ? localization->str(static_cast<LstrId>(704)) :
            localization->format(LSTR_DISMISS_S, pParty->activeCharacter().name));
}

void GUIWindow_MM8AdventurersInn::reloadPortraits() {
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

void GUIWindow_MM8AdventurersInn::selectOption(DialogueId option, bool doubleClick) {
    if (current_screen_type != SCREEN_HOUSE || window_SpeakInHouse.get() != this)
        return;
    // Only an actual currently displayed action can submit a delayed UI message.
    if (!std::ranges::any_of(vButtons, [option](const GUIButton *button) {
        return button->msg == UIMSG_SelectProprietorDialogueOption && button->msg_param == std::to_underlying(option);
    }))
        return;
    option = static_cast<DialogueId>(std::to_underlying(option) & 0xff);
    if (option != DIALOGUE_MM8_INN_ADMIT)
        mm8::cancelRosterAdmissionFromInn(this);
    if (option >= DIALOGUE_MM8_INN_SELECT_1 && option <= DIALOGUE_MM8_INN_SELECT_8) {
        const size_t row = std::to_underlying(option) - std::to_underlying(DIALOGUE_MM8_INN_SELECT_1);
        if (_admissionMode) {
            if (_page * 8 + row < _newOffers.size()) {
                const auto &instance = _newOffers[_page * 8 + row];
                if (!pParty->pCharacters.mm8RosterForInstance(instance.instanceId)) {
                    if (!_selectedAdmissions.erase(instance.instanceId))
                        _selectedAdmissions.insert(instance.instanceId);
                    _previewAdmission = instance.instanceId;
                }
            }
            rebuild();
            return;
        }
        const auto live = mm8::availableInnRecruitOffers(*pParty, customRecruits());
        if (_page * 8 + row < _offers.size()) {
            const auto selected = std::ranges::find(live, _offers[_page * 8 + row]);
            if (selected != live.end()) {
                _selected = *selected;
                if (doubleClick) {
                    const auto offer = *selected;
                    _dismissConfirmation.reset();
                    rebuild();
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS, offer);
                    static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->ShowStatsTab();
                    return;
                }
            }
        }
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_PREVIOUS || option == DIALOGUE_MM8_INN_NEXT) {
        if (option == DIALOGUE_MM8_INN_PREVIOUS && _page)
            --_page;
        else if (option == DIALOGUE_MM8_INN_NEXT && (_page + 1) * 8 < (_admissionMode ? _newOffers.size() : _offers.size()))
            ++_page;
        _selected.reset();
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_CONFIGURED || option == DIALOGUE_MM8_INN_RETAINED) {
        _admissionMode = option == DIALOGUE_MM8_INN_CONFIGURED;
        _page = 0;
        _selected.reset();
        _dismissConfirmation.reset();
        _previewAdmission.reset();
        _selectedAdmissions.clear();
    } else if (option == DIALOGUE_MM8_INN_ADMIT && _admissionMode && !_selectedAdmissions.empty()) {
        try {
            const std::vector<std::string> ids(_selectedAdmissions.begin(), _selectedAdmissions.end());
            const int token = mm8::beginRosterAdmissionCheckpoint(ids);
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Game_OpenSaveGameDialog, token);
        } catch (const std::exception &error) {
            engine->_statusBar->setEvent(error.what());
        }
        return; // The queued outer handler retires this window after this callback returns.
    } else if (option == DIALOGUE_MM8_INN_INSPECT && !_admissionMode && _selected) {
        const auto live = mm8::availableInnRecruitOffers(*pParty, customRecruits());
        const auto found = std::ranges::find(live, *_selected);
        if (found != live.end()) {
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS, *found);
            static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->ShowStatsTab();
        }
        return;
    } else if (option == DIALOGUE_MM8_INN_HIRE && !_admissionMode && _selected) {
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
    mm8::cancelRosterAdmissionFromInn(this);
    if (_admissionMode) {
        _admissionMode = false;
        _page = 0;
        _selectedAdmissions.clear();
        _previewAdmission.reset();
        rebuild();
        return true;
    }
    if (_dismissConfirmation) {
        _dismissConfirmation.reset();
        rebuild();
        return true;
    }
    return false;
}

void GUIWindow_MM8AdventurersInn::Update() {
    if (current_screen_type != SCREEN_HOUSE)
        return;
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
    const size_t count = _admissionMode ? _newOffers.size() : _offers.size();
    for (size_t row = 0; row < 8 && _page * 8 + row < count; ++row) {
        if (_admissionMode) {
            const auto &instance = _newOffers[_page * 8 + row];
            const auto definition = customRecruits()->findDefinition(instance.definitionId);
            render->DrawQuad2D(assets->getIcon(mm8NativeInnBustName(definition->portrait)), offerPosition(row));
            DrawText(assets->pFontSmallnum.get(), offerPosition(row) + Pointi(50, 50), colorTable.White,
                _selectedAdmissions.contains(instance.instanceId) ? "[x]" : "[ ]", frameRect);
        } else {
            const Character &member = pParty->pCharacters.rosterAt(_offers[_page * 8 + row].binding.rosterIndex);
            auto *bust = registeredMM8InnBust(member);
            render->DrawQuad2D(bust ? bust : assets->getIcon(mm8NativeInnBustName(member.uCurrentFace)), offerPosition(row));
        }
    }
    if (_admissionMode) {
        DrawText(assets->pFontArrus.get(), {200, 50}, colorTable.White, "Add configured recruits", frameRect);
        drawPreviewText(assets->pFontArrus.get(),
            "Select recruits, then save.\nThey start inactive and unpaid.", {200, 80, 228, 56}, frameRect);
        if (_previewAdmission) {
            const auto found = std::ranges::find(_newOffers, *_previewAdmission, &mm8::CustomRecruitInstance::instanceId);
            if (found != _newOffers.end()) {
                const auto definition = customRecruits()->findDefinition(found->definitionId);
                drawConfiguredPreview(*definition);
            }
        }
    } else if (_selected) {
        const Character &member = pParty->pCharacters.rosterAt(_selected->binding.rosterIndex);
        GraphicsImage *portrait = registeredMM8InnBust(member);
        if (!portrait)
            portrait = assets->getIcon(mm8NativeInnBustName(member.uCurrentFace));
        render->DrawQuad2D(portrait, {0, 0, portrait->width(), portrait->height()}, {486, 56, 126, 146});
        DrawText(assets->pFontArrus.get(), {200, 50}, colorTable.White, member.name, frameRect);
        DrawText(assets->pFontArrus.get(), {200, 80}, colorTable.White,
            localization->expand(localization->className(member)), frameRect);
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
    if (!_admissionMode && _selected)
        render->DrawQuad2D(assets->getLocalizedIcon("but25u"), {520, 380});
    for (GUIButton *button : vButtons)
        if (button->msg == UIMSG_SelectProprietorDialogueOption &&
            (button->msg_param & 0xff) != std::to_underlying(DIALOGUE_MM8_INN_HIRE) &&
            ((button->msg_param & 0xff) < std::to_underlying(DIALOGUE_MM8_INN_SELECT_1) ||
             (button->msg_param & 0xff) > std::to_underlying(DIALOGUE_MM8_INN_SELECT_8)))
            button->DrawLabel(button->label, assets->pFontArrus.get(), colorTable.White);
}
