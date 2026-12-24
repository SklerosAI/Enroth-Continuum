#include "MM8PartyCreation.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <type_traits>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/MM8/MM8AppearanceRaster.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UIPartyCreation.h"
#include "GUI/UI/UIPopup.h"

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"

static Pointi selectedCreationSkillPosition(int order) {
    return {226 + order % 2 * 104, 106 + order / 2 * 36};
}

static Pointi availableCreationSkillPosition(int index) {
    return index == 8 ? Pointi(274, 370) : Pointi(228 + index % 2 * 100, 234 + index / 2 * 34);
}

static const std::string &mm8CreationBodyBackground(int face) {
    static const auto names = [] {
        std::array<std::string, mm8::kPortraitCount> result;
        for (int i = 0; i < mm8::kPortraitCount; ++i) {
            const auto name = mm8::executable().string(mm8::executable().u32(0x4FEB10 + i * 4));
            if (!name || name->empty())
                throw Exception("MM8 creation portrait {} has no body background", i);
            result[i] = *name;
        }
        return result;
    }();
    return names.at(face);
}

static int nativeCreationNameWidth(GUIFont &font, std::string_view text) {
    // Native 0x4C6A48 counts both bearings of every glyph. Padding retains those inner bearings in GetLineWidth.
    std::string padded = " ";
    padded += text;
    padded += ' ';
    return font.GetLineWidth(padded) - font.GetLineWidth("  ");
}

/**
 * @param hero                          Character being created.
 * @return                              Class name for the creation screen, which also names an enhanced Minotaur's
 *                                      magic path.
 */
static std::string creationClassName(const Character &hero) {
    const auto path = mm8::enhancedMinotaurPath(mm8::characterClassIdentity(hero));
    if (!path)
        return localization->className(hero);
    return fmt::format("{} {}", path == mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK ? "Dark" : "Light", localization->className(hero));
}

static void validateCreationAppearance(const Character &hero) {
    for (auto entry : hero.inventory.equipment())
        if (!hero.CanEquip_RaceAndAlignmentCheck(entry->itemId))
            throw Exception("MM8 creation choice cannot use an equipped item");
    validateMM8AppearanceEquipment(hero, hero.inventory);
}

static void finishMM8Creation(std::string_view name) {
    auto staged = std::make_unique<Character>(pParty->pCharacters.rosterAt(0));
    Character &hero = *staged;
    hero.name = name;
    // Native creation 0x495ED5 chooses the first owned school once, in native skill order12..23.
    // Reopening the book preserves its remembered page, including a valid page whose skill later disappeared.
    for (int page = 0; page < 12; ++page) {
        if (hero.getSkillValue(*mm8::engineSkill(12 + page))) {
            hero.mm8SpellbookPage = page;
            break;
        }
    }
    const auto add = [&hero](Item item) {
        item.SetIdentified();
        if (!hero.inventory.add(item))
            throw Exception("MM8 creation inventory cannot hold a starting item");
    };
    const auto addById = [&hero](ItemId id) {
        if (!mm8::addItemById(&hero.inventory, id, std::to_underlying(ITEM_IDENTIFIED)))
            throw Exception("MM8 creation inventory cannot hold a starting item");
    };
    Item ring;
    pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &ring);
    add(ring);
    const auto &grants = mm8::creationItems();
    for (int native = 0; native < mm8::kSkillCount; ++native) {
        if (!hero.getSkillValue(*mm8::engineSkill(native)))
            continue;
        const auto &grant = grants[native];
        if (grant.item)
            addById(static_cast<ItemId>(grant.item));
        if (grant.reagent)
            addById(static_cast<ItemId>(5 * (40 + grng->random(3))));
        if (grant.nativeSpell) {
            const auto spell = mm8::engineSpell(grant.nativeSpell);
            if (!spell)
                throw Exception("MM8 starting spell {} has no semantic ID", grant.nativeSpell);
            hero.setSpellKnown(*spell);
        }
    }
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    validateCreationAppearance(hero);
    static_assert(std::is_nothrow_move_assignable_v<Character>);
    pParty->pCharacters.rosterAt(0) = std::move(*staged);
}

GUIWindow_MM8PartyCreation::GUIWindow_MM8PartyCreation() :
    GUIWindow(WINDOW_PARTY_CREATION, {0, 0}, render->GetRenderDimensions()),
    _pcNames(mm8::parsePcNames(engine->resources()->eventsData("pcnames.txt"))) {
    _resources = engine->_mm8SessionResources->generation();
    _session = mm8SessionBackingGeneration();
    _party = pParty;
    const auto &resources = engine->_mm8SessionResources->view();
    _classes = resources.classForms->playerCreationForms();
    for (int face = 0; face < mm8::kStartingFaceCount; ++face)
        _appearances.push_back({face, std::nullopt});
    const auto registered = resources.appearances ? resources.appearances->registeredAppearances() : std::vector<mm8::AppearanceIdentity>();
    if (!registered.empty()) {
        // Explicit base-class choices make registered appearances independent of the native face/class link.
        std::vector<mm8::ClassFormIdentity> classes;
        for (int native = 0; native < mm8::kClassCount; ++native)
            if (mm8::isStartingClass(native))
                classes.push_back({native, std::nullopt});
        classes.insert(classes.end(), _classes.begin(), _classes.end());
        _classes = std::move(classes);
        _appearances.insert(_appearances.end(), registered.begin(), registered.end());
    }
    const auto &hero = pParty->pCharacters.rosterAt(0);
    const mm8::AppearanceIdentity initial{hero.uCurrentFace, hero.mm8Appearance ?
        std::optional(hero.mm8Appearance->appearance) : std::nullopt};
    const auto found = std::ranges::find(_appearances, initial);
    if (found == _appearances.end())
        throw Exception("MM8 creation requires an admitted starting appearance");
    _appearanceIndex = found - _appearances.begin();
    _nameRandom.seed(vrng->peek(std::numeric_limits<int>::max()));
    suggestName(pParty->pCharacters.rosterAt(0));
    engine->_messageQueue->clear();
    current_screen_type = SCREEN_PARTY_CREATION;
    _font = GUIFont::LoadFont("create.fnt");
    _background = assets->getLocalizedIcon("makeme.pcx");
    _defaultVoice = hero.uVoiceID;
    // Native creation controls and text rectangles: MM8-Rel.exe 0x4C7A10..0x4C9095.
    const auto imageButton = [&](std::string id, Pointi position, UIMessageType message, int param,
        std::string_view normal, std::string_view pressed, std::string_view hover,
        InputAction action = INPUT_ACTION_INVALID, bool localized = false) {
        const auto image = [&](std::string_view name) { return localized ? assets->getLocalizedIcon(name) : assets->getIcon(name); };
        auto *up = image(normal);
        return CreateButton(std::move(id), position, {up->width() - 1, up->height() - 1}, BUTTON_TYPE_NORMAL, 0, message, param,
            action, "", {image(pressed), up, image(hover)});
    };
    CreateButton("PartyCreation_Name", {70, 77}, {120, _font->GetHeight()}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationChangeName, 0);
    imageButton("PartyCreation_FacePrev", {69, 165}, UIMSG_PlayerCreation_FacePrev, 0, "cc_up_l", "cc_dn_l", "cc_ht_l");
    imageButton("PartyCreation_FaceNext", {161, 165}, UIMSG_PlayerCreation_FaceNext, 0, "cc_up_r", "cc_dn_r", "cc_ht_r");
    imageButton("PartyCreation_VoicePrev", {69, 189}, UIMSG_PlayerCreation_VoicePrev, 0, "cc_up_l", "cc_dn_l", "cc_ht_l");
    imageButton("PartyCreation_VoiceNext", {161, 189}, UIMSG_PlayerCreation_VoiceNext, 0, "cc_up_r", "cc_dn_r", "cc_ht_r");
    imageButton("PartyCreation_VoiceDefault", {93, 214}, UIMSG_MM8CreationVoiceDefault, 0,
        "c_dft_up", "c_dft_dn", "c_dft_ht", INPUT_ACTION_INVALID, true);
    for (int i = 0; i < 7; ++i) {
        const int y = 296 + i * _font->GetHeight();
        CreateButton(fmt::format("PartyCreation_Stat{}", i), {4, y}, {90, _font->GetHeight() - 1},
            BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, i);
        auto *minus = imageButton(fmt::format("PartyCreation_Minus{}", i), {105, y + 2},
            UIMSG_PlayerCreationClickMinus, i, "cminup", "cmindn", "cminht");
        auto *plus = imageButton(fmt::format("PartyCreation_Plus{}", i), {184, y + 2},
            UIMSG_PlayerCreationClickPlus, i, "cplusup", "cplusdn", "cplusht");
        // Keep the complete signed bonus between the actual controls, including their last painted pixel.
        const int left = minus->rect.x + minus->vTextures[1]->width() + 2;
        _statValueBounds[i] = {left, y, plus->rect.x - 2 - left, _font->GetHeight()};
    }
    for (int i = 0; i < 9; ++i)
        CreateButton(fmt::format("PartyCreation_Skill{}", i), availableCreationSkillPosition(i), {99, 27}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_PlayerCreationSelectActiveSkill, i);
    CreateButton("PartyCreation_RemoveSkill3_0", selectedCreationSkillPosition(2), {99, 27}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveUpSkill, 0);
    CreateButton("PartyCreation_RemoveSkill4_0", selectedCreationSkillPosition(3), {99, 27}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveDownSkill, 0);
    imageButton("PartyCreation_Clear", {373, 440}, UIMSG_PlayerCreationClickReset, 0,
        "c_clr_up", "c_clr_dn", "c_clr_ht", INPUT_ACTION_PARTY_CREATION_CLEAR, true);
    imageButton("PartyCreation_Cancel", {459, 440}, UIMSG_Escape, 0, "c_cncl_up", "c_cncl_dn", "c_cncl_ht", INPUT_ACTION_INVALID, true);
    imageButton("PartyCreation_OK", {546, 440}, UIMSG_PlayerCreationClickOK, 0,
        "c_ok_up", "c_ok_dn", "c_ok_ht", INPUT_ACTION_PARTY_CREATION_DONE, true);
    if (!_classes.empty()) {
        CreateButton("PartyCreation_ClassPrev", {68, 119}, {13, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationClass, -1,
                     INPUT_ACTION_INVALID, "Previous class");
        CreateButton("PartyCreation_ClassNext", {182, 119}, {11, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationClass, 1,
                     INPUT_ACTION_INVALID, "Next class");
        CreateButton("PartyCreation_SkillsPrev", {225, 416}, {28, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationSkillPage, -1);
        CreateButton("PartyCreation_SkillsNext", {404, 416}, {28, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationSkillPage, 1);
    }
    loadPortrait(pParty->pCharacters.rosterAt(0));
}

GUIWindow_MM8PartyCreation::~GUIWindow_MM8PartyCreation() {
    keyboardInputHandler->EndTextInput(this); // Creation can close while its name editor owns text input.
    if (_background)
        assets->releaseImage(_background);
}

void GUIWindow_MM8PartyCreation::Update() {
    render->FillRect(frameRect, colorTable.Black); // Transparent room pixels must not retain the previous model/frame.
    render->DrawQuad2D(_background, {0, 0});
    // Extend the native counter backing inside the left pane for the wider raw-value/bonus cells.
    render->DrawQuad2D(_background, {97, 290, 98, 144}, {97, 290, 106, 144});
    if (!resourcesCurrent()) {
        Recti popup(115, 180, 410, 100);
        DrawMessageBox(popup, "Your character pack changed. Press Escape and create a new character again.");
        return;
    }
    Character &hero = pParty->pCharacters.rosterAt(0);
    render->DrawQuad2D(_portrait.get(), {4, 160});
    render->DrawQuad2D(assets->getIcon("selring"), {1, 156});
    render->DrawQuad2D(_bodyBackground.get(), Recti(Pointi(), _bodyBackground->size()), {454, 55, 172, 378});
    for (const auto &layer : _bodyLayers)
        render->DrawQuad2D(layer.image.get(), Recti(Pointi(), layer.image->size()), layer.rectangle);
    if (keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
        hero.name = keyboardInputHandler->GetTextInput();
        _nameTyped = true;
        keyboard_input_status = WINDOW_INPUT_NONE;
    }
    const std::string name = keyboard_input_status == WINDOW_INPUT_IN_PROGRESS ? keyboardInputHandler->GetTextInput() : hero.name;
    const size_t viewStart = std::min(name.size(), keyboardInputHandler->GetTextInputViewStart());
    const std::string_view visibleName = std::string_view(name).substr(viewStart);
    render->DrawTwodVerts(); // Flush the room/body before the name field changes the GPU scissor.
    render->EndTextNew();
    render->SetUIClipRect(Recti(70, 77, 120, _font->GetHeight()));
    // Keep partial glyphs for the field scissor. A render-only space bypasses GUIFont's legacy "null" sentinel.
    const std::string_view renderedName = visibleName == "null" ? std::string_view("null ") : visibleName;
    DrawTextInRect(_font.get(), {70, 77}, colorTable.White, renderedName, std::numeric_limits<int>::max(), 0);
    if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS) {
        const size_t caret = std::clamp(keyboardInputHandler->GetTextInputCursor(), viewStart, name.size());
        DrawFlashingInputCursor(70 + nativeCreationNameWidth(*_font, std::string_view(name).substr(viewStart, caret - viewStart)),
            77, _font.get(), frameRect);
    }
    render->EndTextNew(); // Submit the field's glyphs while its scissor is still active.
    render->ResetUIClipRect();
    const std::string className = creationClassName(hero);
    const int classWidth = _classes.empty() ? 120 : 96;
    GUIFont *classFont = _font->GetLineWidth(className) < classWidth ? _font.get() : assets->pFontSmallnum.get(); // No Minotaur path name fits the creation font.
    DrawTextInRect(classFont, {_classes.empty() ? 70 : 84, 121 + (_font->GetHeight() - classFont->GetHeight()) / 2},
                   colorTable.White, className, classWidth, 0);
    if (!_classes.empty()) {
        DrawText(_font.get(), {71, 121}, colorTable.White, "<", frameRect);
        DrawText(_font.get(), {184, 121}, colorTable.White, ">", frameRect);
    }
    const auto bonus = std::to_string(CharacterCreation_GetUnspentAttributePointCount());
    DrawText(_font.get(), {152 + _font->AlignText_Center(40, bonus), 261}, colorTable.White, bonus, frameRect);
    for (Attribute stat : allStatAttributes()) {
        const int y = 296 + std::to_underlying(stat) * _font->GetHeight();
        DrawText(_font.get(), {4, y}, stat == _selectedStat ? colorTable.PaleCanary : colorTable.White,
                 localization->attributeName(stat), frameRect);
        drawPartyCreationStatValue(hero, stat, hero._stats[stat], _font.get(), _statValueBounds[std::to_underlying(stat)], frameRect);
    }
    for (int order = 0; order < 4; ++order) {
        const Skill skill = hero.GetSkillIdxByOrder(order);
        if (skill != SKILL_INVALID) {
            const auto &label = localization->skillName(skill);
            DrawTitleText(_font.get(), 0, 0, colorTable.White, label, 3,
                Recti(selectedCreationSkillPosition(order), Sizei(100, 34)));
        }
    }
    for (int i = 0; i < 9; ++i) {
        const Skill skill = availableSkill(i);
        if (skill != SKILL_INVALID) {
            const auto &label = localization->skillName(skill);
            DrawTitleText(_font.get(), 0, 0, hero.getSkillValue(skill) ? colorTable.PaleCanary : colorTable.White, label, 3,
                Recti(availableCreationSkillPosition(i), Sizei(100, 34)));
        }
    }
    const int pages = (std::ranges::count(mm8::characterClassForm(hero).rules.startingSkills, 1) + 8) / 9;
    if (pages > 1) {
        DrawText(_font.get(), {232, 417}, colorTable.White, "<", frameRect);
        const auto page = fmt::format("{} / {}", _skillPage + 1, pages);
        DrawText(_font.get(), {260 + _font->AlignText_Center(138, page), 417}, colorTable.White, page, frameRect);
        DrawText(_font.get(), {412, 417}, colorTable.White, ">", frameRect);
    }
    for (auto *button : vButtons)
        if (button->vTextures.size() == 3)
            render->DrawQuad2D(button->vTextures[button->Contains(mouse->position()) ? 2 : 1], button->rect.topLeft());
    if (_showIncompatible) {
        Recti popup(203, 188, 245, 94);
        DrawMessageBox(popup, "That choice cannot display or use your current equipment.");
    }
    if (_showIncomplete) {
        Recti popup(203, 188, 245, 94);
        DrawMessageBox(popup, customCreationPointBudget() ? "Choose two optional skills and spend the points your attributes can still use." :
                       "Choose two optional skills, and spend all bonus points.");
    }
}

Skill GUIWindow_MM8PartyCreation::availableSkill(int row) const {
    if (row < 0 || row >= 9)
        return SKILL_INVALID;
    return pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(9 * _skillPage + row + 4);
}

void GUIWindow_MM8PartyCreation::showHint(Pointi position) {
    if (!resourcesCurrent())
        return;
    auto &hero = pParty->pCharacters.rosterAt(0);
    std::string title, description;
    const auto skillHint = [&](Skill skill) {
        if (skill != SKILL_INVALID) {
            title = localization->skillName(skill);
            description = CharacterUI_GetSkillDescText(hero, skill);
        }
    };
    if (Recti(67, 117, 128, 27).contains(position)) {
        title = creationClassName(hero);
        description = mm8::characterClassForm(hero).rules.description;
    }
    for (int order = 0; order < 4; ++order)
        if (Recti(selectedCreationSkillPosition(order), Sizei(100, 28)).contains(position))
            skillHint(hero.GetSkillIdxByOrder(order));
    for (auto *button : vButtons) {
        if (!button->Contains(position))
            continue;
        switch (button->msg) {
        case UIMSG_PlayerCreation_SelectAttribute:
            if (button->msg_param < 7) {
                const auto stat = static_cast<Attribute>(button->msg_param);
                title = localization->attributeName(stat);
                description = localization->attributeDescription(stat);
            }
            break;
        case UIMSG_PlayerCreationSelectActiveSkill:
            if (button->msg_param < 9)
                skillHint(availableSkill(button->msg_param));
            break;
        case UIMSG_PlayerCreationClickPlus:
            title = localization->str(LSTR_ADD);
            description = localization->str(LSTR_ADDS_A_POINT_FROM_THE_HIGHLIGHTED_SKILL);
            break;
        case UIMSG_PlayerCreationClickMinus:
            title = localization->str(LSTR_SUBTRACT);
            description = localization->str(LSTR_SUBTRACTS_A_POINT_FROM_THE_HIGHLIGHTED);
            break;
        case UIMSG_PlayerCreationClickOK:
            title = localization->str(LSTR_OK_BUTTON);
            description = localization->str(LSTR_CLICK_HERE_TO_ACCEPT_THIS_PARTY_AND);
            break;
        case UIMSG_PlayerCreationClickReset:
            title = localization->str(LSTR_CLEAR_BUTTON);
            description = localization->str(LSTR_CLEARS_ALL_PARTY_STATS_AND_SKILLS);
            break;
        default:
            break;
        }
    }
    for (Attribute stat : allStatAttributes()) {
        if (_statValueBounds[std::to_underlying(stat)].contains(position)) {
            title = localization->attributeName(stat);
            description = localization->attributeDescription(stat);
        }
    }
    if (description.empty())
        return;
    constexpr int width = 360;
    const int heading = _font->CalcTextHeight(title, width, 0) + 8;
    Recti popup(128, 40, 384, std::min(400, heading + assets->pFontSmallnum->CalcTextHeight(description, width, 1) + 30));
    render->EndTextNew(); // Flush the creation labels before the popup changes the renderer's clip.
    DrawMessageBox(popup, "");
    const Recti content(popup.x + 12, popup.y + 12, width, popup.h - 24);
    render->SetUIClipRect(content);
    DrawTitleText(_font.get(), 0, 0, colorTable.PaleCanary, title, 3, content);
    const auto wrapped = assets->pFontSmallnum->WrapText(description, width, 1);
    DrawText(assets->pFontSmallnum.get(), {1, heading}, colorTable.White, wrapped, content, content.bottomRight().y);
    render->EndTextNew();
    render->ResetUIClipRect();
}

void GUIWindow_MM8PartyCreation::processMessages() {
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType message;
        int param, unused;
        engine->_messageQueue->popMessage(&message, &param, &unused);
        if (!resourcesCurrent()) {
            if (message == UIMSG_Escape || message == UIMSG_ChangeGameState)
                uGameState = GAME_FINISHED;
            continue; // An old numeric choice cannot act on replacement definitions.
        }
        Character &hero = pParty->pCharacters.rosterAt(0);
        for (auto *button : vButtons)
            if (button->msg == message && button->msg_param == static_cast<unsigned>(param) && !button->vTextures.empty()) {
                new OnButtonClick(button->rect.topLeft(), {0, 0}, button, {}, false);
                break;
            }
        _showIncomplete = false;
        _showIncompatible = false;
        switch (message) {
        case UIMSG_MM8CreationClass:
            if (!_classes.empty() && (param == -1 || param == 1))
                changeClass(param);
            break;
        case UIMSG_MM8CreationSkillPage: {
            const auto &codes = mm8::characterClassForm(hero).rules.startingSkills;
            const int pages = (std::ranges::count(codes, 1) + 8) / 9;
            if (pages > 1 && (param == -1 || param == 1))
                _skillPage = (_skillPage + param + pages) % pages;
            break;
        }
        case UIMSG_PlayerCreationChangeName:
            if (keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
                // Refocusing keeps the native widget's text, including a Return not yet drawn by Update.
                // A suggested name isn't edited. MM8-Rel.exe opens the field empty, 0x458C04.
                const std::string name = keyboard_input_status == WINDOW_INPUT_CONFIRMED ? keyboardInputHandler->GetTextInput() :
                    _nameTyped ? hero.name : std::string();
                keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 31, this, Io::TextInputMode::NATIVE_ASCII,
                [this](std::string_view text) { return nativeCreationNameWidth(*_font, text); }, 120);
                keyboardInputHandler->SetTextInput(name);
            }
            break;
        case UIMSG_PlayerCreation_FacePrev: changeFace(-1); break;
        case UIMSG_PlayerCreation_FaceNext: changeFace(1); break;
        case UIMSG_PlayerCreation_VoicePrev: changeVoice(-1); break;
        case UIMSG_PlayerCreation_VoiceNext: changeVoice(1); break;
        case UIMSG_MM8CreationVoiceDefault: changeVoice(0); break;
        case UIMSG_PlayerCreation_SelectAttribute: _selectedStat = static_cast<Attribute>(param); break;
        case UIMSG_PlayerCreationClickMinus: hero.DecreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickPlus: hero.IncreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickReset: resetChoices(); break;
        case UIMSG_PlayerCreationSelectActiveSkill: {
            const Skill skill = availableSkill(param);
            if (skill != SKILL_INVALID && hero.GetSkillIdxByOrder(3) == SKILL_INVALID)
                hero.setSkillValue(skill, CombinedSkillValue::novice());
            break;
        }
        case UIMSG_PlayerCreationRemoveUpSkill:
        case UIMSG_PlayerCreationRemoveDownSkill: {
            const Skill skill = hero.GetSkillIdxByOrder(message == UIMSG_PlayerCreationRemoveUpSkill ? 2 : 3);
            if (skill != SKILL_INVALID)
                hero.setSkillValue(skill, CombinedSkillValue::none());
            break;
        }
        case UIMSG_PlayerCreationClickOK:
            if (canFinishCreationPointAllocation() && hero.GetSkillIdxByOrder(3) != SKILL_INVALID) {
                hero.health = hero.GetMaxHealth();
                hero.mana = hero.GetMaxMana();
                uGameState = GAME_STATE_STARTING_NEW_GAME;
            } else {
                _showIncomplete = true;
            }
            break;
        case UIMSG_Escape:
        case UIMSG_ChangeGameState: uGameState = GAME_FINISHED; break;
        default: break;
        }
    }
}

bool GUIWindow_MM8PartyCreation::completeCreation() {
    if (!resourcesCurrent() || GetCurrentMenuID() != MENU_NEWGAME || uGameState != GAME_STATE_PLAYING)
        return false;
    const auto &hero = pParty->pCharacters.rosterAt(0);
    if (mm8::characterClassIdentity(hero) != selectedClass(hero.uCurrentFace) ||
        !canFinishCreationPointAllocation())
        return false;
    const auto &identity = _appearances.at(_appearanceIndex);
    if (hero.uCurrentFace != identity.nativeShadow || (hero.mm8Appearance ?
            std::optional(hero.mm8Appearance->appearance) : std::nullopt) != identity.appearance)
        return false;
    try {
        validateCreationAppearance(hero);
    } catch (const Exception &) {
        return false;
    }
    const auto &codes = mm8::characterClassForm(hero).rules.startingSkills;
    int optional = 0;
    for (int index = 0; index < mm8::kSkillCount; ++index) {
        const auto value = hero.getSkillValue(*mm8::engineSkill(index));
        if (codes[index] == 2 ? value != CombinedSkillValue::novice() : codes[index] == 1 ?
            value && value != CombinedSkillValue::novice() : !!value)
            return false;
        optional += codes[index] == 1 && !!value;
    }
    if (optional != 2)
        return false;
    // Native final admission reads the current widget text without requiring Return first.
    const bool editingName = keyboard_input_status == WINDOW_INPUT_IN_PROGRESS || keyboard_input_status == WINDOW_INPUT_CONFIRMED;
    finishMM8Creation(editingName ? keyboardInputHandler->GetTextInput() : hero.name); // Name and grants stage before publication.
    return true;
}

bool GUIWindow_MM8PartyCreation::acceptsNameInput() const {
    return resourcesCurrent() && keyboard_input_status == WINDOW_INPUT_IN_PROGRESS;
}

bool GUIWindow_MM8PartyCreation::resourcesCurrent() const {
    return engine && engine->gameTitle() == GameTitle::MM8 && pParty && pParty == _party &&
        pParty->pCharacters.gameTitle() == GameTitle::MM8 && pParty->pCharacters.size() == 1 &&
        pParty->pCharacters.rosterIdAt(0) == 0 && mm8SessionBackingGeneration() == _session && pGUIWindow_CurrentMenu.get() == this &&
        engine->_mm8SessionResources && engine->_mm8SessionResources->generation() == _resources;
}

static mm8::ClassFormIdentity linkedMM8CreationClass(int face) {
    const int native = mm8::portraitRules().nativeClasses.at(face);
    const auto path = engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    return native == 8 && path ? mm8::enhancedMinotaurClass(*path, false) : mm8::ClassFormIdentity{native, std::nullopt};
}

mm8::ClassFormIdentity GUIWindow_MM8PartyCreation::selectedClass(int face) const {
    return _classIndex < 0 ? linkedMM8CreationClass(face) : _classes.at(_classIndex);
}

/**
 * @param forms                         Explicit starting choices, in their offered order.
 * @return                              Every class a native face can start as, in native face order, each followed by
 *                                      the explicit forms that share its native class.
 */
static std::vector<mm8::ClassFormIdentity> nativeFaceClassCycle(const std::vector<mm8::ClassFormIdentity> &forms) {
    std::vector<mm8::ClassFormIdentity> cycle;
    const auto add = [&cycle](const mm8::ClassFormIdentity &identity) {
        if (!std::ranges::contains(cycle, identity))
            cycle.push_back(identity);
    };
    const auto &natives = mm8::portraitRules().nativeClasses;
    for (int face = 0; face < mm8::kStartingFaceCount; ++face) {
        const int native = natives.at(face);
        if (std::ranges::contains(cycle, native, &mm8::ClassFormIdentity::nativeShadow))
            continue;
        add(linkedMM8CreationClass(face));
        for (const auto &form : forms)
            if (form.nativeShadow == native)
                add(form);
    }
    for (const auto &form : forms)
        add(form);
    return cycle;
}

void GUIWindow_MM8PartyCreation::changeClass(int direction) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    int next = 0;
    size_t appearance = _appearanceIndex;
    if (hero.mm8Appearance) {
        const int count = static_cast<int>(_classes.size());
        next = (_classIndex + direction + count) % count;
    } else {
        const auto cycle = nativeFaceClassCycle(_classes);
        const auto current = std::ranges::find(cycle, mm8::characterClassIdentity(hero));
        assert(current != cycle.end());
        const auto &wanted = cycle.at((current - cycle.begin() + cycle.size() + direction) % cycle.size());
        const auto chosen = std::ranges::find(_classes, wanted);
        next = chosen == _classes.end() ? -1 : static_cast<int>(chosen - _classes.begin());
        const auto &natives = mm8::portraitRules().nativeClasses;
        if (natives.at(hero.uCurrentFace) != wanted.nativeShadow) {
            const auto face = std::ranges::find_if(_appearances, [&](const mm8::AppearanceIdentity &identity) {
                return !identity.appearance && natives.at(identity.nativeShadow) == wanted.nativeShadow;
            });
            if (face != _appearances.end())
                appearance = face - _appearances.begin();
        }
    }
    if (appearance != _appearanceIndex) {
        chooseAppearanceAndClass(appearance, next);
        return;
    }
    auto staged = std::make_unique<Character>(hero);
    try {
        mm8::resetCharacterCreation(*staged, next < 0 ?
            linkedMM8CreationClass(hero.uCurrentFace) : _classes.at(next));
        suggestName(*staged);
        validateCreationAppearance(*staged);
    } catch (const Exception &) {
        _showIncompatible = true;
        return;
    }
    hero = std::move(*staged);
    _nameTyped = false;
    _classIndex = next;
    _skillPage = 0;
    _showIncomplete = false;
}

void GUIWindow_MM8PartyCreation::changeFace(int direction) {
    chooseAppearanceAndClass((_appearanceIndex + _appearances.size() + direction) % _appearances.size(), _classIndex);
}

void GUIWindow_MM8PartyCreation::chooseAppearanceAndClass(size_t next, int classIndex) {
    Character &hero = pParty->pCharacters.rosterAt(0);
    const auto &identity = _appearances.at(next);
    auto staged = std::make_unique<Character>(hero);
    staged->uCurrentFace = identity.nativeShadow;
    staged->mm8Appearance.reset();
    int nextClass = classIndex;
    try {
        if (identity.appearance) {
            const auto *definition = engine->_mm8SessionResources->view().appearances->resolve(identity);
            staged->mm8Appearance = mm8::AppearanceSelection{*identity.appearance, definition->model};
            if (nextClass < 0) {
                const auto found = std::ranges::find(_classes, mm8::characterClassIdentity(hero));
                if (found == _classes.end())
                    throw Exception("MM8 registered appearance requires an explicit starting class");
                nextClass = found - _classes.begin();
            }
        }
        if (!identity.appearance)
            staged->uVoiceID = staged->uCurrentFace;
        // The native body cache follows the face, independently of a retained registered body's voice.
        const auto &portraits = engine->_mm8SessionResources->view().portraits;
        staged->uSex = staged->uCurrentFace < mm8::kClassFaceCount ? portraits.sexes[staged->uCurrentFace] : SEX_MALE;
        if (staged->uSex != SEX_MALE && staged->uSex != SEX_FEMALE)
            throw Exception("MM8 creation requires a defined native face sex");
        if (nextClass < 0)
            mm8::resetCharacterCreation(*staged, linkedMM8CreationClass(staged->uCurrentFace));
        else if (classIndex != _classIndex)
            mm8::resetCharacterCreation(*staged, _classes.at(nextClass));
        suggestName(*staged);
        validateCreationAppearance(*staged);
        loadPortrait(*staged); // All owned preview images materialize before the character/choice publication.
    } catch (const Exception &) {
        _showIncompatible = true;
        return;
    }
    hero = std::move(*staged);
    _nameTyped = false;
    _defaultVoice = hero.uVoiceID;
    _appearanceIndex = next;
    _classIndex = nextClass;
    _skillPage = 0;
    _showIncomplete = false;
}

void GUIWindow_MM8PartyCreation::changeVoice(int direction) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto &sexes = mm8::portraitRules().sexes;
    constexpr int count = mm8::kStartingFaceCount; // Original voice arrows wrap at 23, 0x4341BA..0x434233.
    const Sex sex = hero.uSex; // Native arrows compare each voice with the selected face, 0x4341AE..0x434233.
    if (!direction) {
        hero.uVoiceID = _defaultVoice;
    } else {
        do {
            hero.uVoiceID = (hero.uVoiceID + direction + count) % count;
        } while (sexes.at(hero.uVoiceID) != sex);
    }
    pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
    pAudioPlayer->stopVoiceSounds();
    hero.playReaction(SPEECH_PICK_ME);
}

void GUIWindow_MM8PartyCreation::loadPortrait(const Character &hero) {
    const int face = hero.uCurrentFace;
    if (face == _loadedFace && hero.mm8Appearance == _loadedSelection)
        return;
    if (hero.mm8Appearance) {
        const auto &catalog = *engine->_mm8SessionResources->view().appearances;
        const auto *definition = catalog.resolve({face, hero.mm8Appearance->appearance});
        if (definition->model != hero.mm8Appearance->model)
            throw Exception("MM8 creation appearance needs an exact model version");
        auto selection = hero.mm8Appearance;
        auto portrait = GraphicsImage::Create(RgbaImage::copy(catalog.image(definition->portraits[0])));
        auto background = GraphicsImage::Create(RgbaImage::copy(catalog.image(definition->creationBackground)));
        auto scene = mm8::makeAppearanceScene(catalog, definition->identity, definition->model, {}, false);
        const bool articulated = std::ranges::any_of(scene.layers, [](const auto &layer) { return layer.pose == "body"; });
        if (articulated)
            std::erase_if(scene.layers, [](const auto &layer) { return layer.pose == "background"; });
        auto raster = mm8::rasterizeAppearanceScene(scene, {}, Recti(Pointi(), mm8::appearancePaperdollCanvas));
        constexpr Recti viewport(456, 57, 168, 374);
        const double scale = std::min(double(viewport.w) / mm8::appearancePaperdollCanvas.w,
                                      double(viewport.h) / mm8::appearancePaperdollCanvas.h);
        const Sizei fitted(std::lround(mm8::appearancePaperdollCanvas.w * scale), std::lround(mm8::appearancePaperdollCanvas.h * scale));
        const Pointi origin = viewport.topLeft() + Pointi((viewport.w - fitted.w) / 2, (viewport.h - fitted.h) / 2);
        std::vector<BodyLayer> body;
        for (const auto &layer : raster.layers) {
            auto image = GraphicsImage::Create(RgbaImage::copy(raster.images.at(layer.imageIndex)));
            const auto map = [&](Pointi point) { return origin + Pointi(std::lround(point.x * scale), std::lround(point.y * scale)); };
            body.push_back({Recti(map(layer.position), map(layer.position + Pointi(image->width(), image->height()))), std::move(image)});
        }
        _portrait = std::move(portrait);
        _bodyBackground = std::move(background);
        _bodyLayers = std::move(body);
        _loadedFace = face;
        _loadedSelection.swap(selection);
        return;
    }
    const std::string &stem = mm8::portraitRules().stems.at(face);
    auto portrait = GraphicsImage::Create(RgbaImage::copy(assets->getIcon(stem + "01")->rgba()));
    // Use the native bare pose's separate arms as well as its torso/legs, keeping their fitted offsets together.
    const auto bare = makeMM8BarePaperdollLayers(face);
    std::vector<BodyLayer> body;
    Pointi offset;
    Pointi minimum(std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
    Pointi maximum(std::numeric_limits<int>::min(), std::numeric_limits<int>::min());
    for (const auto &layer : bare) {
        RgbaImage pixels = engine->resources()->icon(layer.image);
        if (!pixels)
            throw Exception("MM8 creation body part is unavailable");
        if (layer.appearancePose == "body")
            offset = Pointi(540 - pixels.width() / 2, 100) - layer.position;
        for (Color &pixel : pixels.pixels())
            if (pixel == Color(0, 252, 252))
                pixel = Color();
        for (int y = 0; y < pixels.height(); ++y)
            for (int x = 0; x < pixels.width(); ++x)
                if (pixels[y][x].a) {
                    const Pointi point = layer.position + Pointi(x, y);
                    minimum.x = std::min(minimum.x, point.x);
                    minimum.y = std::min(minimum.y, point.y);
                    maximum.x = std::max(maximum.x, point.x + 1);
                    maximum.y = std::max(maximum.y, point.y + 1);
                }
        body.push_back({Recti(layer.position, pixels.size()), GraphicsImage::Create(std::move(pixels))});
    }
    if (maximum.x <= minimum.x || maximum.y <= minimum.y)
        throw Exception("MM8 creation body has no visible pixels");
    // Fit the complete visible silhouette, not the torso image's transparent margins. Preserve every joint offset.
    constexpr Recti viewport(456, 57, 168, 374); // Two-pixel inset within the native creation body panel.
    const Sizei visible(maximum.x - minimum.x, maximum.y - minimum.y);
    const double scale = std::min({1.0, double(viewport.w) / visible.w, double(viewport.h) / visible.h});
    const Sizei fitted(std::lround(visible.w * scale), std::lround(visible.h * scale));
    const Pointi origin(std::clamp(minimum.x + offset.x, viewport.x, viewport.x + viewport.w - fitted.w),
                        std::clamp(minimum.y + offset.y, viewport.y, viewport.y + viewport.h - fitted.h));
    const auto map = [&](Pointi point) {
        return origin + Pointi(std::lround((point.x - minimum.x) * scale), std::lround((point.y - minimum.y) * scale));
    };
    for (auto &layer : body)
        layer.rectangle = Recti(map(layer.rectangle.topLeft()), map(layer.rectangle.bottomRight()));
    auto background = GraphicsImage::Create(RgbaImage::copy(assets->getIcon(mm8CreationBodyBackground(face))->rgba()));
    _portrait = std::move(portrait);
    _bodyLayers = std::move(body);
    _bodyBackground = std::move(background);
    _loadedFace = face;
    _loadedSelection.reset();
}

void GUIWindow_MM8PartyCreation::resetChoices() {
    Character &hero = pParty->pCharacters.rosterAt(0);
    mm8::resetCharacterCreation(hero, selectedClass(hero.uCurrentFace));
    suggestName(hero);
    _nameTyped = false;
    _skillPage = 0;
    _showIncomplete = false;
}

void GUIWindow_MM8PartyCreation::suggestName(Character &hero) {
    hero.name = _pcNames.draw(hero.classType, hero.uSex, _nameRandom); // MM8-Rel.exe draws one on every creation reset, 0x492094.
}
