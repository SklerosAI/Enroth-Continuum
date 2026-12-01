#include "MM8PartyCreation.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/Exception.h"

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

void finishMM8Creation() {
    Character &hero = pParty->pCharacters.rosterAt(0);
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
}

GUIWindow_MM8PartyCreation::GUIWindow_MM8PartyCreation() :
    GUIWindow(WINDOW_PARTY_CREATION, {0, 0}, render->GetRenderDimensions()) {
    engine->_messageQueue->clear();
    current_screen_type = SCREEN_PARTY_CREATION;
    _font = GUIFont::LoadFont("cchar.fnt");
    _background = assets->getLocalizedIcon("makeme.pcx");
    CreateButton("PartyCreation_Name", {67, 74}, {128, 24}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationChangeName, 0);
    CreateButton("PartyCreation_FacePrev", {72, 205}, {28, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, 0);
    CreateButton("PartyCreation_FaceNext", {165, 205}, {28, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, 0);
    for (int i = 0; i < 7; ++i) {
        const int y = 296 + i * 19;
        CreateButton(fmt::format("PartyCreation_Stat{}", i), {6, y}, {143, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, i);
        CreateButton(fmt::format("PartyCreation_Minus{}", i), {151, y}, {18, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickMinus, i);
        CreateButton(fmt::format("PartyCreation_Plus{}", i), {175, y}, {18, 18}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickPlus, i);
    }
    for (int i = 0; i < 9; ++i)
        CreateButton(fmt::format("PartyCreation_Skill{}", i), {224, 223 + i * 21}, {207, 20}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_PlayerCreationSelectActiveSkill, i);
    CreateButton("PartyCreation_RemoveSkill3_0", {224, 139}, {207, 22}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveUpSkill, 0);
    CreateButton("PartyCreation_RemoveSkill4_0", {224, 162}, {207, 22}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveDownSkill, 0);
    CreateButton("PartyCreation_Clear", {18, 445}, {110, 28}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickReset, 0,
                 INPUT_ACTION_PARTY_CREATION_CLEAR);
    CreateButton("PartyCreation_OK", {514, 445}, {110, 28}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickOK, 0,
                 INPUT_ACTION_PARTY_CREATION_DONE);
    loadPortrait();
}

GUIWindow_MM8PartyCreation::~GUIWindow_MM8PartyCreation() {
    for (GraphicsImage *image : {_background, _portrait, _body, _bodyBackground})
        if (image)
            assets->releaseImage(image);
}

void GUIWindow_MM8PartyCreation::loadPortrait() {
    const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    if (face == _loadedFace)
        return;
    for (GraphicsImage *image : {_portrait, _body, _bodyBackground})
        if (image)
            assets->releaseImage(image);
    const std::string &stem = mm8::portraitRules().stems.at(face);
    _portrait = assets->getIcon(stem + "01");
    _body = assets->getIcon(stem.substr(0, stem.size() - 1) + "bod");
    _bodyBackground = assets->getIcon(mm8CreationBodyBackground(face));
    _loadedFace = face;
}

void GUIWindow_MM8PartyCreation::resetChoices() {
    Character &hero = pParty->pCharacters.rosterAt(0);
    hero.ChangeClass(*mm8::engineClass(mm8::portraitRules().nativeClasses.at(hero.uCurrentFace)));
    _showIncomplete = false;
}

void GUIWindow_MM8PartyCreation::changeFace(int direction) {
    Character &hero = pParty->pCharacters.rosterAt(0);
    hero.uCurrentFace = (hero.uCurrentFace + direction + mm8::kStartingFaceCount) % mm8::kStartingFaceCount;
    hero.uVoiceID = hero.uCurrentFace;
    hero.SetSexByVoice();
    resetChoices();
    loadPortrait();
}

void GUIWindow_MM8PartyCreation::processMessages() {
    Character &hero = pParty->pCharacters.rosterAt(0);
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType message;
        int param, unused;
        engine->_messageQueue->popMessage(&message, &param, &unused);
        _showIncomplete = false;
        switch (message) {
        case UIMSG_PlayerCreationChangeName:
            keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 31, this);
            break;
        case UIMSG_PlayerCreation_FacePrev: changeFace(-1); break;
        case UIMSG_PlayerCreation_FaceNext: changeFace(1); break;
        case UIMSG_PlayerCreation_SelectAttribute: _selectedStat = static_cast<Attribute>(param); break;
        case UIMSG_PlayerCreationClickMinus: hero.DecreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickPlus: hero.IncreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickReset: resetChoices(); break;
        case UIMSG_PlayerCreationSelectActiveSkill: {
            const Skill skill = hero.GetSkillIdxByOrder(param + 4);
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
            if (CharacterCreation_GetUnspentAttributePointCount() == 0 && hero.GetSkillIdxByOrder(3) != SKILL_INVALID &&
                hero.name.find_first_not_of(' ') != std::string::npos) {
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

void GUIWindow_MM8PartyCreation::Update() {
    Character &hero = pParty->pCharacters.rosterAt(0);
    render->DrawQuad2D(_background, {0, 0});
    render->DrawQuad2D(_portrait, {106, 205});
    render->DrawQuad2D(_bodyBackground, Recti(Pointi(), _bodyBackground->size()), {454, 55, 172, 378});
    render->DrawQuad2D(_body, {540 - _body->width() / 2, 100});
    if (keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
        const std::string input = keyboardInputHandler->GetTextInput();
        if (input.find_first_not_of(' ') != std::string::npos)
            hero.name = input;
        keyboard_input_status = WINDOW_INPUT_NONE;
    }
    const std::string name = keyboard_input_status == WINDOW_INPUT_IN_PROGRESS ? keyboardInputHandler->GetTextInput() : hero.name;
    DrawTextInRect(_font.get(), {72, 78}, colorTable.White, name, 120, 0);
    if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS)
        DrawFlashingInputCursor(72 + _font->GetLineWidth(name), 78, _font.get(), frameRect);
    DrawTextInRect(_font.get(), {70, 121}, colorTable.White, localization->className(hero.classType), 122, 1);
    DrawText(_font.get(), {78, 216}, colorTable.White, "<", frameRect);
    DrawText(_font.get(), {176, 216}, colorTable.White, ">", frameRect);
    DrawText(_font.get(), {154, 264}, colorTable.White, std::to_string(CharacterCreation_GetUnspentAttributePointCount()), frameRect);
    for (Attribute stat : allStatAttributes()) {
        const int y = 297 + std::to_underlying(stat) * 19;
        DrawText(_font.get(), {7, y}, stat == _selectedStat ? colorTable.PaleCanary : colorTable.White,
                 localization->attributeName(stat), frameRect);
        DrawText(_font.get(), {110, y}, hero.GetStatColor(stat), std::to_string(hero._stats[stat]), frameRect);
        DrawText(_font.get(), {156, y}, colorTable.White, "-", frameRect);
        DrawText(_font.get(), {180, y}, colorTable.White, "+", frameRect);
    }
    for (int order = 0; order < 4; ++order) {
        const Skill skill = hero.GetSkillIdxByOrder(order);
        if (skill != SKILL_INVALID)
            DrawText(_font.get(), {229, 94 + order * 23}, colorTable.White, localization->skillName(skill), frameRect);
    }
    for (int i = 0; i < 9; ++i) {
        const Skill skill = hero.GetSkillIdxByOrder(i + 4);
        if (skill != SKILL_INVALID)
            DrawText(_font.get(), {229, 224 + i * 21}, hero.getSkillValue(skill) ? colorTable.PaleCanary : colorTable.White,
                     localization->skillName(skill), frameRect);
    }
    DrawText(_font.get(), {23, 450}, colorTable.White, "Clear", frameRect);
    DrawText(_font.get(), {537, 450}, colorTable.White, "Create", frameRect);
    if (_showIncomplete) {
        Recti popup(203, 188, 245, 94);
        DrawMessageBox(popup, "Choose a name and two optional skills, and spend all bonus points.");
    }
}
