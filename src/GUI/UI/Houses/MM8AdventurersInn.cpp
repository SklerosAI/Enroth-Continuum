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
#include "Engine/MM8/MM8Skills.h"
#include "Utility/Exception.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Hud.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/Houses/MM8InnLayout.h"

#include "Utility/String/Ascii.h"

std::string mm8NativeInnBustName(int face) {
    if (face < 0 || face >= mm8::kPortraitCount)
        throw Exception("MM8 Inn bust requires a valid native face");
    // MM8-Rel.exe 0x4CAC8B..0x4CAC99 increments the stored face before formatting npc29%02d.
    return fmt::format("npc29{:02}", face + 1);
}

mm8::RecruitVenue mm8InnVenue(HouseId house) {
    return {house, ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName)};
}

static const mm8::CustomRecruitCatalog *customRecruits() {
    return engine->_mm8SessionResources ? engine->_mm8SessionResources->view().customRecruits : nullptr;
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

static void drawRecruitSummary(Character &member, std::string_view biography, int biographyBottom, Recti window) {
    // Native 0x4CB84A keeps the abbreviated roster summary separate from the full character record.
    GUIFont *font = assets->pFontArrus.get();
    const int step = font->GetHeight() + 2;
    int y = 47;
    const auto field = [&](LstrId label, std::string_view value, int x, int width) {
        drawPreviewText(font, fmt::format("{}: {}", localization->str(label), value),
            {x, y, width, font->GetHeight()}, window);
    };
    field(LSTR_NAME, member.name, 192, 250);
    y += step;
    field(LSTR_CLASS, localization->className(member), 192, 250);
    y += step;
    field(LSTR_HP, fmt::format("{}", member.health), 192, 132);
    field(LSTR_LEVEL, fmt::format("{}", member.GetActualLevel()), 332, 124);
    y += step;
    field(LSTR_AC, fmt::format("{}", member.GetActualAC()), 192, 132);
    field(LSTR_SP, fmt::format("{}", member.mana), 332, 124);
    y += step;
    field(LSTR_ATTACK, fmt::format("{:+}", member.GetActualAttack(false)), 192, 132);
    field(LSTR_DMG, member.GetMeleeDamageString(), 332, 124);
    y += step;
    field(LSTR_SHOOT, fmt::format("{:+}", member.GetRangedAttack()), 192, 132);
    field(LSTR_DMG, member.GetRangedDamageString(), 332, 124);
    y += step;
    int knownSkills = 0;
    for (int native = 0; native < 39; ++native)
        if (member.getSkillValue(*mm8::engineSkill(native)))
            ++knownSkills;
    field(LSTR_SKILLS, fmt::format("{}", knownSkills), 192, 132);
    field(LSTR_POINTS, fmt::format("{}", member.uSkillPoints), 332, 124);
    y += step;
    field(LSTR_COND, localization->characterConditionName(member.GetMajorConditionIdx()), 192, 250);
    y += step;
    field(LSTR_QSPELL, member.uQuickSpell == SPELL_NONE ? localization->str(LSTR_NONE) :
        pSpellStats->pInfos[member.uQuickSpell].pShortName, 192, 250);
    y += 3 * step;
    drawPreviewText(font, biography, {192, y, 250, std::max(0, biographyBottom - y)}, window);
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
    if (!_offers.empty()) {
        _selected = _offers.front();
        rebuild();
    }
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
    _offers = mm8::availableInnRecruitOffers(*pParty, customRecruits(), mm8InnVenue(houseId()));
    for (size_t roster = 0; _offers.empty() && roster < 50; ++roster)
        if (!pParty->pCharacters.activeIndexForRoster(roster))
            _offers.push_back({pParty->pCharacters.mm8BindingForRoster(roster)});
    _newOffers.clear();
    if (const auto *catalog = customRecruits())
        for (const auto &instance : catalog->instances())
            if (!mm8::isBuiltinRecruitId(instance.instanceId) && !pParty->pCharacters.mm8RosterForInstance(instance.instanceId))
                _newOffers.push_back(instance); // Builtins join a loaded campaign without being asked for.
    std::erase_if(_selectedAdmissions, [&](const auto &id) {
        return std::ranges::find(_newOffers, id, &mm8::CustomRecruitInstance::instanceId) == _newOffers.end();
    });
    const size_t count = _admissionMode ? _newOffers.size() : _offers.size();
    if (_scrollRow * mm8InnScrollStride >= count)
        _scrollRow = count == 0 ? 0 : (count - 1) / mm8InnScrollStride;
    if (_selected && !std::ranges::contains(_offers, *_selected))
        _selected.reset();
    const Sizei exitSize = assets->getLocalizedIcon("but24u")->size();
    pBtn_ExitCancel = CreateButton("MM8Inn_Exit", mm8InnExitPosition, {exitSize.w - 1, exitSize.h - 1},
        BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_BUILDING),
        {assets->getLocalizedIcon("but24u"), assets->getLocalizedIcon("but24d")});
    constexpr std::array<InputAction, 5> actions = {INPUT_ACTION_SELECT_CHAR_1, INPUT_ACTION_SELECT_CHAR_2,
        INPUT_ACTION_SELECT_CHAR_3, INPUT_ACTION_SELECT_CHAR_4, INPUT_ACTION_SELECT_CHAR_5};
    for (int slot = 0; slot < static_cast<int>(pParty->pCharacters.size()); ++slot)
        CreateButton(fmt::format("Game_Character{}", slot + 1), mm8HudPortraitPosition(slot),
            {mm8HudPortraitHitSize.w - 1, mm8HudPortraitHitSize.h - 1},
            BUTTON_TYPE_CHARACTER, 94, UIMSG_SelectCharacter, slot, actions[slot]);
    auto action = [&](std::string id, Pointi position, Sizei size, DialogueId dialogue, const std::string &label) {
        // Layout sizes are physical half-open image/rect bounds; CreateButton still takes inclusive extents.
        return CreateButton(id, position, {size.w - 1, size.h - 1}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectProprietorDialogueOption,
            0x40000000 | generation | std::to_underlying(dialogue), INPUT_ACTION_INVALID, label);
    };
    const size_t first = _scrollRow * mm8InnScrollStride;
    for (size_t row = 0; row < mm8InnVisibleOffers && first + row < count; ++row) {
        const auto dialogue = static_cast<DialogueId>(std::to_underlying(DIALOGUE_MM8_INN_SELECT_1) + row);
        if (_admissionMode) {
            const auto &instance = _newOffers[first + row];
            const auto definition = customRecruits()->findDefinition(instance.definitionId);
            action(fmt::format("MM8Inn_ConfiguredOffer{}", row + 1), mm8InnOfferPosition(row), mm8InnOfferSize, dialogue,
                fmt::format("{} [{}]", definition->name, instance.instanceId));
        } else {
            const Character &member = pParty->pCharacters.rosterAt(_offers[first + row].binding.rosterIndex);
            action(fmt::format("MM8Inn_Offer{}", row + 1), mm8InnOfferPosition(row), mm8InnOfferSize, dialogue, member.name);
        }
    }
    if (_scrollRow) {
        GUIButton *button = action("MM8Inn_Previous", mm8InnPreviousPosition, assets->getIcon("ar_up_up")->size(),
            DIALOGUE_MM8_INN_PREVIOUS, "Previous recruits");
        button->vTextures = {assets->getIcon("ar_up_up"), assets->getIcon("ar_up_dn")};
    }
    if ((_scrollRow + 1) * mm8InnScrollStride < count) {
        GUIButton *button = action("MM8Inn_Next", mm8InnNextPosition, assets->getIcon("ar_dn_up")->size(),
            DIALOGUE_MM8_INN_NEXT, "Next recruits");
        button->vTextures = {assets->getIcon("ar_dn_up"), assets->getIcon("ar_dn_dn")};
    }
    if (_admissionMode) {
        action("MM8Inn_ExistingRoster", mm8InnInspectRect.topLeft(), mm8InnInspectRect.size(), DIALOGUE_MM8_INN_RETAINED, "Roster");
        if (!_selectedAdmissions.empty())
            action("MM8Inn_AddToCampaign", mm8InnDismissRect.topLeft(), mm8InnDismissRect.size(), DIALOGUE_MM8_INN_ADMIT,
                fmt::format("Add {} recruit{}", _selectedAdmissions.size(), _selectedAdmissions.size() == 1 ? "" : "s"));
    } else if (!_newOffers.empty()) {
        action("MM8Inn_ConfiguredRecruits", mm8InnConfiguredRect.topLeft(), mm8InnConfiguredRect.size(),
            DIALOGUE_MM8_INN_CONFIGURED, "New configured recruits");
    }
    if (!_admissionMode && _selected) {
        GUIButton *hire = action("MM8Inn_Hire", mm8InnHirePosition, assets->getLocalizedIcon("but25u")->size(),
            DIALOGUE_MM8_INN_HIRE, localization->str(LSTR_HIRE));
        hire->vTextures = {assets->getLocalizedIcon("but25u"), assets->getLocalizedIcon("but25d")};
        action("MM8Inn_Inspect", mm8InnInspectRect.topLeft(), mm8InnInspectRect.size(), DIALOGUE_MM8_INN_INSPECT, "Inspect");
    }
    const auto active = pParty->hasActiveCharacter() ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), customRecruits()) : std::nullopt;
    _displayedActive = active;
    if (_dismissConfirmation != active)
        _dismissConfirmation.reset();
    // Native 0x4CCA26 protects occupied slot one, rather than the roster-zero identity.
    if (!_admissionMode && active && pParty->activeCharacterIndex() > 0 && pParty->pCharacters.size() > 1)
        action("MM8Inn_Dismiss", mm8InnDismissRect.topLeft(), mm8InnDismissRect.size(), DIALOGUE_MM8_INN_DISMISS,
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
            if (_scrollRow * mm8InnScrollStride + row < _newOffers.size()) {
                const auto &instance = _newOffers[_scrollRow * mm8InnScrollStride + row];
                if (!pParty->pCharacters.mm8RosterForInstance(instance.instanceId)) {
                    if (!_selectedAdmissions.erase(instance.instanceId))
                        _selectedAdmissions.insert(instance.instanceId);
                    _previewAdmission = instance.instanceId;
                }
            }
            rebuild();
            return;
        }
        const auto live = mm8::availableInnRecruitOffers(*pParty, customRecruits(), mm8InnVenue(houseId()));
        if (_scrollRow * mm8InnScrollStride + row < _offers.size()) {
            const auto selected = std::ranges::find(live, _offers[_scrollRow * mm8InnScrollStride + row]);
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
        if (option == DIALOGUE_MM8_INN_PREVIOUS && _scrollRow)
            --_scrollRow;
        else if (option == DIALOGUE_MM8_INN_NEXT &&
                 (_scrollRow + 1) * mm8InnScrollStride < (_admissionMode ? _newOffers.size() : _offers.size()))
            ++_scrollRow;
        _selected.reset();
        _dismissConfirmation.reset();
    } else if (option == DIALOGUE_MM8_INN_CONFIGURED || option == DIALOGUE_MM8_INN_RETAINED) {
        _admissionMode = option == DIALOGUE_MM8_INN_CONFIGURED;
        _scrollRow = 0;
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
        const auto live = mm8::availableInnRecruitOffers(*pParty, customRecruits(), mm8InnVenue(houseId()));
        const auto found = std::ranges::find(live, *_selected);
        if (found != live.end()) {
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS, *found);
            static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->ShowStatsTab();
        }
        return;
    } else if (option == DIALOGUE_MM8_INN_HIRE && !_admissionMode && _selected) {
        const auto result = mm8::recruitRosterCharacter(*pParty, *_selected, mm8::RosterActionPolicy::ROSTER_ACTION_INN, customRecruits(),
            mm8InnVenue(houseId()));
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
        _scrollRow = 0;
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
    drawMM8Hud();
    render->DrawQuad2D(assets->getIcon("rost_bg"), mm8InnBackgroundPosition);
    render->DrawQuad2D(assets->getIcon("ib-8pxbar"), mm8InnSeparatorPosition);
    const size_t count = _admissionMode ? _newOffers.size() : _offers.size();
    const size_t first = _scrollRow * mm8InnScrollStride;
    const int selectionFrame = 1 + static_cast<int>((animTimer->time().realtimeMilliseconds() / 250) % 4);
    for (size_t row = 0; row < mm8InnVisibleOffers && first + row < count; ++row) {
        bool selected = false;
        if (_admissionMode) {
            const auto &instance = _newOffers[first + row];
            const auto definition = customRecruits()->findDefinition(instance.definitionId);
            render->DrawQuad2D(assets->getIcon(mm8NativeInnBustName(definition->portrait)), mm8InnOfferPosition(row));
            selected = _selectedAdmissions.contains(instance.instanceId);
            DrawText(assets->pFontSmallnum.get(), mm8InnOfferPosition(row) + Pointi(43, 50), colorTable.White,
                selected ? "[x]" : "[ ]", frameRect);
        } else {
            const auto &offer = _offers[first + row];
            const Character &member = pParty->pCharacters.rosterAt(offer.binding.rosterIndex);
            auto *bust = registeredMM8InnBust(member);
            render->DrawQuad2D(bust ? bust : assets->getIcon(mm8NativeInnBustName(member.uCurrentFace)), mm8InnOfferPosition(row));
            selected = _selected == offer;
        }
        if (selected)
            render->DrawQuad2D(assets->getIcon(fmt::format("rost_HL{}", selectionFrame)), mm8InnSelectionPosition(row));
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
    } else if (_selected || pParty->hasActiveCharacter()) {
        // The native right view is the equipped paperdoll, not an enlarged portrait. Drawing a copy keeps retained
        // recruits read-only and forces the body view independently of a previously inspected jewelry tab.
        Character preview = _selected ? pParty->pCharacters.rosterAt(_selected->binding.rosterIndex) : pParty->activeCharacter();
        CharacterUI_DrawPaperdoll(&preview, false);
        std::string biography = preview.mm8Biography;
        if (_selected && _selected->binding.rosterIndex >= 50 && customRecruits()) {
            const auto definition = customRecruits()->findDefinition(_selected->binding.definitionId);
            if (definition && !pParty->pCharacters.mm8FirstHirePaid(_selected->binding.rosterIndex))
                biography = fmt::format("Hiring fee: {} gold\n{}", definition->hireCost, biography);
        }
        drawRecruitSummary(preview, biography, _newOffers.empty() ? 334 : 307, frameRect);
    }
    render->DrawQuad2D(assets->getLocalizedIcon("but24u"), mm8InnExitPosition);
    if (!_admissionMode && _selected)
        render->DrawQuad2D(assets->getLocalizedIcon("but25u"), mm8InnHirePosition);
    for (GUIButton *button : vButtons) {
        if (button->msg != UIMSG_SelectProprietorDialogueOption)
            continue;
        const auto option = static_cast<DialogueId>(button->msg_param & 0xff);
        if (option == DIALOGUE_MM8_INN_PREVIOUS || option == DIALOGUE_MM8_INN_NEXT) {
            render->DrawQuad2D(assets->getIcon(option == DIALOGUE_MM8_INN_PREVIOUS ? "ar_up_up" : "ar_dn_up"), button->rect.topLeft());
        } else if (option != DIALOGUE_MM8_INN_HIRE &&
                   (option < DIALOGUE_MM8_INN_SELECT_1 || option > DIALOGUE_MM8_INN_SELECT_8)) {
            render->FillRect(button->rect, Color(77, 85, 69));
            render->FillRect({button->rect.x + 1, button->rect.y + 1, button->rect.w - 2, button->rect.h - 2}, Color(34, 43, 35));
            drawPreviewText(assets->pFontLucida.get(), button->label,
                {button->rect.x + 4, button->rect.y + 4, button->rect.w - 8, button->rect.h - 4}, frameRect);
        }
    }
}
