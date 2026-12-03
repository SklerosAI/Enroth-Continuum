#include "MM8PartyCreation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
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

static void validateCreationAppearance(const Character &hero) {
    for (auto entry : hero.inventory.equipment())
        if (!hero.CanEquip_RaceAndAlignmentCheck(entry->itemId))
            throw Exception("MM8 creation choice cannot use an equipped item");
    validateMM8AppearanceEquipment(hero, hero.inventory);
}

static void finishMM8Creation() {
    auto staged = std::make_unique<Character>(pParty->pCharacters.rosterAt(0));
    Character &hero = *staged;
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
    GUIWindow(WINDOW_PARTY_CREATION, {0, 0}, render->GetRenderDimensions()) {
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
    engine->_messageQueue->clear();
    current_screen_type = SCREEN_PARTY_CREATION;
    _font = GUIFont::LoadFont("arrus.fnt");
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
    if (!_classes.empty()) {
        CreateButton("PartyCreation_ClassPrev", {56, 117}, {15, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationClass, -1,
                     INPUT_ACTION_INVALID, "Previous class");
        CreateButton("PartyCreation_ClassNext", {197, 117}, {18, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationClass, 1,
                     INPUT_ACTION_INVALID, "Next class");
        CreateButton("PartyCreation_SkillsPrev", {225, 416}, {28, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationSkillPage, -1);
        CreateButton("PartyCreation_SkillsNext", {404, 416}, {28, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8CreationSkillPage, 1);
    }
    loadPortrait(pParty->pCharacters.rosterAt(0));
}

GUIWindow_MM8PartyCreation::~GUIWindow_MM8PartyCreation() {
    if (_background)
        assets->releaseImage(_background);
}

void GUIWindow_MM8PartyCreation::Update() {
    render->FillRect(frameRect, colorTable.Black); // Transparent room pixels must not retain the previous model/frame.
    render->DrawQuad2D(_background, {0, 0});
    if (!resourcesCurrent()) {
        Recti popup(115, 180, 410, 100);
        DrawMessageBox(popup, "Your character pack changed. Press Escape and create a new character again.");
        return;
    }
    Character &hero = pParty->pCharacters.rosterAt(0);
    render->DrawQuad2D(_portrait.get(), Recti(Pointi(), _portrait->size()),
                       {132 - 22 * _portrait->width() / _portrait->height(), 205,
                        44 * _portrait->width() / _portrait->height(), 44});
    render->DrawQuad2D(_bodyBackground.get(), Recti(Pointi(), _bodyBackground->size()), {454, 55, 172, 378});
    for (const auto &layer : _bodyLayers)
        render->DrawQuad2D(layer.image.get(), Recti(Pointi(), layer.image->size()), layer.rectangle);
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
    DrawTextInRect(_font.get(), {72, 123}, colorTable.White,
                   localization->className(hero), 122, 1);
    if (!_classes.empty()) {
        DrawText(_font.get(), {58, 123}, colorTable.White, "<", frameRect);
        DrawText(_font.get(), {199, 123}, colorTable.White, ">", frameRect);
    }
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
        const Skill skill = hero.GetSkillIdxByOrder(9 * _skillPage + i + 4);
        if (skill != SKILL_INVALID)
            DrawText(_font.get(), {229, 224 + i * 21}, hero.getSkillValue(skill) ? colorTable.PaleCanary : colorTable.White,
                     localization->skillName(skill), frameRect);
    }
    const int pages = (std::ranges::count(mm8::characterClassForm(hero).rules.startingSkills, 1) + 8) / 9;
    if (pages > 1) {
        DrawText(_font.get(), {232, 417}, colorTable.White, "<", frameRect);
        DrawTextInRect(_font.get(), {260, 417}, colorTable.White, fmt::format("{} / {}", _skillPage + 1, pages), 138, 1);
        DrawText(_font.get(), {412, 417}, colorTable.White, ">", frameRect);
    }
    DrawText(_font.get(), {23, 450}, colorTable.White, "Clear", frameRect);
    DrawText(_font.get(), {537, 450}, colorTable.White, "Create", frameRect);
    if (_showIncompatible) {
        Recti popup(203, 188, 245, 94);
        DrawMessageBox(popup, "That choice cannot display or use your current equipment.");
    }
    if (_showIncomplete) {
        Recti popup(203, 188, 245, 94);
        DrawMessageBox(popup, "Choose a name and two optional skills, and spend all bonus points.");
    }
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
            keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 31, this);
            break;
        case UIMSG_PlayerCreation_FacePrev: changeFace(-1); break;
        case UIMSG_PlayerCreation_FaceNext: changeFace(1); break;
        case UIMSG_PlayerCreation_SelectAttribute: _selectedStat = static_cast<Attribute>(param); break;
        case UIMSG_PlayerCreationClickMinus: hero.DecreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickPlus: hero.IncreaseAttribute(static_cast<Attribute>(param)); break;
        case UIMSG_PlayerCreationClickReset: resetChoices(); break;
        case UIMSG_PlayerCreationSelectActiveSkill: {
            const Skill skill = hero.GetSkillIdxByOrder(9 * _skillPage + param + 4);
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

bool GUIWindow_MM8PartyCreation::completeCreation() {
    if (!resourcesCurrent() || GetCurrentMenuID() != MENU_NEWGAME || uGameState != GAME_STATE_PLAYING)
        return false;
    const auto &hero = pParty->pCharacters.rosterAt(0);
    if (mm8::characterClassIdentity(hero) != selectedClass(hero.uCurrentFace) ||
        CharacterCreation_GetUnspentAttributePointCount() != 0 || hero.name.find_first_not_of(' ') == std::string::npos)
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
    finishMM8Creation(); // All generated inventory, spell grants and vitals stage before the body publication.
    return true;
}

bool GUIWindow_MM8PartyCreation::resourcesCurrent() const {
    return engine && engine->gameTitle() == GameTitle::MM8 && pParty && pParty == _party &&
        pParty->pCharacters.gameTitle() == GameTitle::MM8 && pParty->pCharacters.size() == 1 &&
        pParty->pCharacters.rosterIdAt(0) == 0 && mm8SessionBackingGeneration() == _session && pGUIWindow_CurrentMenu.get() == this &&
        engine->_mm8SessionResources && engine->_mm8SessionResources->generation() == _resources;
}

mm8::ClassFormIdentity GUIWindow_MM8PartyCreation::selectedClass(int face) const {
    return _classIndex < 0 ? mm8::ClassFormIdentity{mm8::portraitRules().nativeClasses.at(face), std::nullopt} : _classes.at(_classIndex);
}

void GUIWindow_MM8PartyCreation::changeClass(int direction) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    const bool linked = !hero.mm8Appearance;
    const int count = static_cast<int>(_classes.size()) + (linked ? 1 : 0);
    const int next = linked ? (_classIndex + 1 + direction + count) % count - 1 :
        (_classIndex + direction + count) % count;
    auto staged = std::make_unique<Character>(hero);
    try {
        mm8::resetCharacterCreation(*staged, next < 0 ?
            mm8::ClassFormIdentity{mm8::portraitRules().nativeClasses.at(hero.uCurrentFace), std::nullopt} : _classes.at(next));
        validateCreationAppearance(*staged);
    } catch (const Exception &) {
        _showIncompatible = true;
        return;
    }
    hero = std::move(*staged);
    _classIndex = next;
    _skillPage = 0;
    _showIncomplete = false;
}

void GUIWindow_MM8PartyCreation::changeFace(int direction) {
    Character &hero = pParty->pCharacters.rosterAt(0);
    const size_t next = (_appearanceIndex + _appearances.size() + direction) % _appearances.size();
    const auto &identity = _appearances.at(next);
    auto staged = std::make_unique<Character>(hero);
    staged->uCurrentFace = identity.nativeShadow;
    staged->mm8Appearance.reset();
    int nextClass = _classIndex;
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
        staged->SetSexByVoice(); // A registered wire face does not invent or require a native voice entry.
        if (nextClass < 0)
            mm8::resetCharacterCreation(*staged, selectedClass(staged->uCurrentFace));
        validateCreationAppearance(*staged);
        loadPortrait(*staged); // All owned preview images materialize before the character/choice publication.
    } catch (const Exception &) {
        _showIncompatible = true;
        return;
    }
    hero = std::move(*staged);
    _appearanceIndex = next;
    _classIndex = nextClass;
    _skillPage = 0;
    _showIncomplete = false;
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
    _skillPage = 0;
    _showIncomplete = false;
}
