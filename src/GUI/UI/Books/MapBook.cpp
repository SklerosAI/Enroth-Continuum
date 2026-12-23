#include "MapBook.h"

#include <array>
#include <algorithm>
#include <bit>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8MapNotes.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Books/MM6BookLayout.h"
#include "GUI/UI/Books/TownPortalBook.h"
#include "GUI/UI/Books/WorldMap.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/Exception.h"

#include "Utility/AcceptanceRed.h"

void DrawBook_Map_sub(int tl_x, int tl_y, int br_x, int br_y);

GraphicsImage *ui_book_map_background = nullptr;

/**
 * A button of MM8-Rel.exe's map section. It shows `down` while it is pressed, `hover` under the mouse and `up`
 * otherwise. An empty name draws nothing.
 */
struct MM8MapButton {
    std::string_view id;
    std::string_view up;
    std::string_view down;
    std::string_view hover;
    Pointi position;
    BookButtonAction action;
    InputAction inputAction;
    LstrId label;
};

static constexpr std::array<MM8MapButton, 6> mm8MapButtons = {{
    {"MapBook_ZoomIn", "irt09r", "irt09b", "", {483, 39}, BOOK_ZOOM_IN, INPUT_ACTION_ZOOM_IN, LSTR_ZOOM_IN}, // 0x4CE92E
    {"MapBook_ZoomOut", "irt10r", "irt10b", "", {483, 91}, BOOK_ZOOM_OUT, INPUT_ACTION_ZOOM_OUT, LSTR_ZOOM_OUT}, // 0x4CE994
    {"MapBook_North", "", "irb-1_nd", "irb-1_nh", {122, 14}, BOOK_SCROLL_UP, INPUT_ACTION_DIALOG_UP, LSTR_SCROLL_UP}, // 0x4CEA2C
    {"MapBook_South", "", "irb-1_sd", "irb-1_sh", {122, 75}, BOOK_SCROLL_DOWN, INPUT_ACTION_DIALOG_DOWN, LSTR_SCROLL_DOWN}, // 0x4CEA92
    {"MapBook_East", "", "irb-1_ed", "irb-1_eh", {155, 45}, BOOK_SCROLL_RIGHT, INPUT_ACTION_DIALOG_RIGHT, LSTR_SCROLL_RIGHT}, // 0x4CEAF8
    {"MapBook_West", "", "irb-1_wd", "irb-1_wh", {90, 45}, BOOK_SCROLL_LEFT, INPUT_ACTION_DIALOG_LEFT, LSTR_SCROLL_LEFT}, // 0x4CEB5B
}};

static constexpr SoundId kMM8MapButtonSound = static_cast<SoundId>(74); // MM8's StartMainChoice01, 0x4138FE.

static constexpr std::string_view kWorldMapLabel = "World map";
static constexpr std::string_view kLocalMapLabel = "Local map";
static constexpr Pointi kMM7WorldMapTab = {397, 76}; // Below Zoom Out, clear of every town on the Town Portal map.
static constexpr Pointi kMM7WorldMapTabOff = {408, 76};
static constexpr Pointi kMM8WorldMapButton = {483, 192}; // The notes book's second category slot, clear of every town on the Town Portal map.

namespace {
constexpr Recti mm8NoteCanvas(151, 128, 264, 264);
constexpr Recti mm8NoteTextField(107, 410, 356, 18);
constexpr Recti mm8WorldMapFrame(129, 143, 309, 232);
constexpr Recti mm8WorldMapCanvas(151, 165, 264, 198);
constexpr std::array<Pointi, 3> mm8NoteControlPositions = {{{483, 250}, {483, 295}, {483, 340}}};
constexpr std::array<std::string_view, 3> mm8NoteControlUp = {"irt11r", "irt13r", "irt12r"};
constexpr std::array<std::string_view, 3> mm8NoteControlDown = {"irt11b", "irt13b", "irt12b"};

std::vector<uint8_t> *currentMM8Notes() {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        return nullptr;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        return &pIndoor->mm8MapNotes;
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
        return &pOutdoor->mm8MapNotes;
    return nullptr;
}

mm8::MapNotePoint noteMapCenter() {
    if (viewparams->uMapBookMapZoom == 384)
        return {viewparams->indoor_center_x, viewparams->indoor_center_y};
    return {viewparams->sViewCenterX, viewparams->sViewCenterY};
}

Pointi noteScreenPoint(const mm8::MapNote &note) {
    const auto center = noteMapCenter();
    const auto position = mm8::mapNoteToScreen(note.x, note.y, center.x, center.y,
        viewparams->uMapBookMapZoom, uCurrentlyLoadedLevelType == LEVEL_INDOOR);
    return {position.x, position.y};
}

bool noteCenterVisible(Pointi point) {
    // Native drawing permits a center on the inclusive clipping edge, with the marker partially clipped.
    return point.x >= 151 && point.x <= 415 && point.y >= 128 && point.y <= 392;
}

std::optional<size_t> pickedMM8Note(const mm8::MapNotes &notes, Pointi point) {
    if (!mm8NoteCanvas.contains(point))
        return std::nullopt;
    std::optional<size_t> picked;
    for (size_t index = 0; index < mm8::MapNotes::kCapacity; ++index) {
        const auto note = notes.at(index);
        if (!note.active)
            continue;
        const Pointi center = noteScreenPoint(note);
        if (noteCenterVisible(center) && Recti(center - Pointi(5, 5), Sizei(10, 10)).contains(point))
            picked = index; // Native pixel IDs are overwritten in slot order, so the last overlapping slot wins.
    }
    return picked;
}
} // namespace

GUIWindow_MapBook::GUIWindow_MapBook() {
    this->eWindowType = WINDOW_MAPS_BOOK;
    initializeMM8BookTabs();
    viewparams->sViewCenterX = pParty->pos.x;
    viewparams->sViewCenterY = pParty->pos.y;
    viewparams->ClampMapViewPosition();
    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{546, 353}, Sizei{0, 0}, pBtn_Maps);

    if (engine->gameTitle() == GameTitle::MM6) {
        ui_book_button1_on = assets->getIcon("zoom+on");
        ui_book_button2_on = assets->getIcon("zoom-on");
        ui_book_button3_on = assets->getIcon("tabNon");
        ui_book_button4_on = assets->getIcon("tabSon");
        ui_book_button5_on = assets->getIcon("tabEon");
        ui_book_button6_on = assets->getIcon("tabWon");
        ui_book_button1_off = assets->getIcon("zoom+off");
        ui_book_button2_off = assets->getIcon("zoom-off");
        ui_book_button3_off = assets->getIcon("tabNoff");
        ui_book_button4_off = assets->getIcon("tabSoff");
        ui_book_button5_off = assets->getIcon("tabEoff");
        ui_book_button6_off = assets->getIcon("tabWoff");

        pBtn_Book_1 = createMM6Tab(mm6::books::kZoomInTabY, BOOK_ZOOM_IN, INPUT_ACTION_ZOOM_IN, localization->str(LSTR_ZOOM_IN), ui_book_button1_on);
        pBtn_Book_2 = createMM6Tab(mm6::books::kZoomOutTabY, BOOK_ZOOM_OUT, INPUT_ACTION_ZOOM_OUT, localization->str(LSTR_ZOOM_OUT), ui_book_button2_on);
        pBtn_Book_3 = createMM6Tab(mm6::books::kNorthTabY, BOOK_SCROLL_UP, INPUT_ACTION_DIALOG_UP, localization->str(LSTR_SCROLL_UP), ui_book_button3_on);
        pBtn_Book_4 = createMM6Tab(mm6::books::kSouthTabY, BOOK_SCROLL_DOWN, INPUT_ACTION_DIALOG_DOWN, localization->str(LSTR_SCROLL_DOWN), ui_book_button4_on);
        pBtn_Book_5 = createMM6Tab(mm6::books::kEastTabY, BOOK_SCROLL_RIGHT, INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_RIGHT), ui_book_button5_on);
        pBtn_Book_6 = createMM6Tab(mm6::books::kWestTabY, BOOK_SCROLL_LEFT, INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_LEFT), ui_book_button6_on);
        ui_book_button7_on = assets->getIcon("anot3on"); // The notes book's obelisk tab.
        ui_book_button7_off = assets->getIcon("anot3off");
        _worldMapButton = createMM6Tab(mm6::books::kWorldMapTabY, BOOK_WORLD_MAP, INPUT_ACTION_INVALID, kWorldMapLabel, ui_book_button7_on);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        ui_book_map_background = assets->getIcon("irbgrnd");
        _mm8Header = assets->getIcon("irb-1"); // 0x4CE9B9
        for (size_t i = 0; i < mm8MapButtons.size(); ++i) {
            const MM8MapButton &button = mm8MapButtons[i];
            GraphicsImage *down = assets->getIcon(button.down);
            _mm8Buttons[i] = CreateButton(std::string(button.id), button.position, down->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
                                          std::to_underlying(button.action), button.inputAction, localization->str(button.label), {down});
        }
        ui_book_button7_on = assets->getIcon("irt05r"); // The notes book's obelisk button.
        ui_book_button7_off = assets->getIcon("irt05b");
        _worldMapButton = CreateButton(kMM8WorldMapButton, ui_book_button7_off->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
                                       std::to_underlying(BOOK_WORLD_MAP), INPUT_ACTION_INVALID, kWorldMapLabel, {ui_book_button7_off});
        vButtons.front()->id = "MapBook_Close";
        vButtons.front()->rect = Recti(Pointi(555, 445), assets->getLocalizedIcon("c_close_up")->size()); // 0x4CE85B
        CreateButton("MapBook_NotesCanvas", mm8NoteCanvas.topLeft(), mm8NoteCanvas.size(), BUTTON_TYPE_NORMAL, 0,
            UIMSG_MM8MapNoteEdit, 0, INPUT_ACTION_INVALID);
        constexpr std::array<std::string_view, 3> ids = {"MapBook_NoteSave", "MapBook_NoteDelete", "MapBook_NoteCancel"};
        for (size_t i = 0; i < ids.size(); ++i)
            _mm8NoteControls[i] = CreateButton(std::string(ids[i]), {}, {}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8MapNoteControl, i, INPUT_ACTION_INVALID);
    } else {
        ui_book_map_background = assets->getIcon("sbmap");
        ui_book_button1_on = assets->getIcon("zoom-on");
        ui_book_button2_on = assets->getIcon("zoot-on");
        ui_book_button3_on = assets->getIcon("tabNon");
        ui_book_button4_on = assets->getIcon("tabSon");
        ui_book_button5_on = assets->getIcon("tabEon");
        ui_book_button6_on = assets->getIcon("tabWon");
        ui_book_button1_off = assets->getIcon("zoom-off");
        ui_book_button2_off = assets->getIcon("zoot-off");
        ui_book_button3_off = assets->getIcon("tabNoff");
        ui_book_button4_off = assets->getIcon("tabSoff");
        ui_book_button5_off = assets->getIcon("tabEoff");
        ui_book_button6_off = assets->getIcon("tabWoff");

        pBtn_Book_1 = CreateButton(pViewport.topLeft() + Pointi(398, 1), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_ZOOM_IN), INPUT_ACTION_ZOOM_IN, localization->str(LSTR_ZOOM_IN), {ui_book_button1_on});
        pBtn_Book_2 = CreateButton(pViewport.topLeft() + Pointi(398, 38), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_ZOOM_OUT), INPUT_ACTION_ZOOM_OUT, localization->str(LSTR_ZOOM_OUT), {ui_book_button2_on});
        pBtn_Book_3 = CreateButton(pViewport.topLeft() + Pointi(397, 113), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_SCROLL_UP), INPUT_ACTION_DIALOG_UP, localization->str(LSTR_SCROLL_UP), {ui_book_button3_on});
        pBtn_Book_4 = CreateButton(pViewport.topLeft() + Pointi(397, 150), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_SCROLL_DOWN), INPUT_ACTION_DIALOG_DOWN, localization->str(LSTR_SCROLL_DOWN), {ui_book_button4_on});
        pBtn_Book_5 = CreateButton(pViewport.topLeft() + Pointi(397, 188), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_SCROLL_RIGHT), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_RIGHT), {ui_book_button5_on});
        pBtn_Book_6 = CreateButton(pViewport.topLeft() + Pointi(397, 226), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_SCROLL_LEFT), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_LEFT), {ui_book_button6_on});
        ui_book_button7_on = assets->getIcon("tab-an-3b"); // The notes book's obelisk tab.
        ui_book_button7_off = assets->getIcon("tab-an-3a");
        _worldMapButton = CreateButton(pViewport.topLeft() + kMM7WorldMapTab, {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
             std::to_underlying(BOOK_WORLD_MAP), INPUT_ACTION_INVALID, kWorldMapLabel, {ui_book_button7_on});
    }
    _worldMapButton->id = "MapBook_WorldMap";
}

GUIWindow_MapBook::~GUIWindow_MapBook() {
    keyboardInputHandler->EndTextInput(this);
}

void GUIWindow_MapBook::showMM8NoteControls(bool visible) {
    for (size_t i = 0; i < _mm8NoteControls.size(); ++i)
        if (_mm8NoteControls[i])
            _mm8NoteControls[i]->rect = visible ? Recti(mm8NoteControlPositions[i], assets->getLocalizedIcon(mm8NoteControlUp[i])->size()) : Recti();
}

bool GUIWindow_MapBook::cancelMM8Note() {
    if (!_mm8EditingNote)
        return false;
    keyboardInputHandler->EndTextInput(this);
    keyboard_input_status = WINDOW_INPUT_NONE;
    _mm8EditingNote = false;
    _mm8NoteIndex.reset();
    _mm8NoteSnapshot.clear();
    showMM8NoteControls(false);
    return true;
}

bool GUIWindow_MapBook::acceptsMM8NoteInput() const {
    return engine && engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_BOOKS &&
        pGUIWindow_CurrentMenu.get() == this && _mm8EditingNote && keyboard_input_status == WINDOW_INPUT_IN_PROGRESS &&
        std::to_underlying(engine->_currentLoadedMapId) == _mm8NoteMap;
}

void GUIWindow_MapBook::beginMM8Note() {
    auto *owner = currentMM8Notes();
    if (_worldMap || !owner || owner->size() != mm8::MapNotes::kSize || !mm8NoteCanvas.contains(mouse->position()))
        return;
    const mm8::MapNotes notes(*owner);
    if (notes.count() == static_cast<int32_t>(mm8::MapNotes::kCapacity)) {
        engine->_statusBar->setEvent("The map cannot hold another note."); // Native0x43069B checks the maintained count.
        return;
    }
    cancelMM8Note();
    _mm8NoteIndex = pickedMM8Note(notes, mouse->position());
    const auto center = noteMapCenter();
    _mm8NotePosition = mm8::mapNoteFromScreen(mouse->position().x, mouse->position().y, center.x, center.y,
        viewparams->uMapBookMapZoom, uCurrentlyLoadedLevelType == LEVEL_INDOOR);
    _mm8NoteSnapshot = *owner;
    _mm8NoteMap = std::to_underlying(engine->_currentLoadedMapId);
    _mm8EditingNote = true;
    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, mm8::MapNotes::kTextLimit, this, Io::TextInputMode::NATIVE_ASCII,
        [](std::string_view text) { return assets->pFontArrus->GetLineWidth(text); }, mm8NoteTextField.w);
    if (_mm8NoteIndex)
        keyboardInputHandler->SetTextInput(notes.at(*_mm8NoteIndex).text);
    showMM8NoteControls(true);
}

void GUIWindow_MapBook::controlMM8Note(int action) {
    if (!_mm8EditingNote || action < 0 || action > 2)
        return;
    if (action == 2) {
        cancelMM8Note();
        return;
    }
    auto *owner = currentMM8Notes();
    if (!owner || std::to_underlying(engine->_currentLoadedMapId) != _mm8NoteMap || *owner != _mm8NoteSnapshot) {
        cancelMM8Note();
        engine->_statusBar->setEvent("The map changed. Open the note again.");
        return;
    }
    mm8::MapNotes notes(*owner);
    const bool changed = action == 1 ? (!_mm8NoteIndex || notes.remove(*_mm8NoteIndex)) :
        _mm8NoteIndex ? notes.edit(*_mm8NoteIndex, keyboardInputHandler->GetTextInput()) :
        notes.add(keyboardInputHandler->GetTextInput(), _mm8NotePosition.x, _mm8NotePosition.y).has_value();
    if (changed)
        *owner = notes.bytes();
    cancelMM8Note();
    if (!changed)
        engine->_statusBar->setEvent("This map note cannot be changed.");
}

std::string GUIWindow_MapBook::mm8NoteHint(Pointi point) const {
    const auto *owner = currentMM8Notes();
    if (!owner || owner->size() != mm8::MapNotes::kSize)
        return {};
    const mm8::MapNotes notes(*owner);
    const auto picked = pickedMM8Note(notes, point);
    return picked ? notes.at(*picked).text : std::string();
}

void GUIWindow_MapBook::drawMM8Notes() {
    const auto *owner = currentMM8Notes();
    if (!owner || owner->size() != mm8::MapNotes::kSize)
        return;
    const mm8::MapNotes notes(*owner);
    render->SetUIClipRect(mm8NoteCanvas);
    for (size_t index = 0; index < mm8::MapNotes::kCapacity; ++index) {
        const auto note = notes.at(index);
        if (!note.active)
            continue;
        const Pointi center = noteScreenPoint(note);
        if (noteCenterVisible(center))
            render->DrawQuad2D(assets->getIcon(note.id ? "map-pin2" : "map-pin"), center - Pointi(5, 5));
    }
    render->ResetUIClipRect();
    if (!_mm8EditingNote)
        return;
    for (size_t i = 0; i < _mm8NoteControls.size(); ++i)
        render->DrawQuad2D(assets->getLocalizedIcon(_mm8NoteControls[i]->field_2C_is_pushed ? mm8NoteControlDown[i] : mm8NoteControlUp[i]),
            mm8NoteControlPositions[i]);
    const std::string &text = keyboardInputHandler->GetTextInput();
    const size_t start = std::min(text.size(), keyboardInputHandler->GetTextInputViewStart());
    const std::string_view visible = std::string_view(text).substr(start);
    render->DrawTwodVerts();
    render->EndTextNew();
    render->SetUIClipRect(mm8NoteTextField);
    DrawTextInRect(assets->pFontArrus.get(), mm8NoteTextField.topLeft(), colorTable.White,
        visible == "null" ? std::string_view("null ") : visible, mm8NoteTextField.w, 0);
    const size_t caret = std::clamp(keyboardInputHandler->GetTextInputCursor(), start, text.size());
    DrawFlashingInputCursor(mm8NoteTextField.x + assets->pFontArrus->GetLineWidth(std::string_view(text).substr(start, caret - start)),
        mm8NoteTextField.y, assets->pFontArrus.get(), frameRect);
    render->EndTextNew();
    render->ResetUIClipRect();
}

/**
 * @return                              Which of the eight `game_ui_minimap_dirs` arrows points where the party looks.
 */
static int partyArrowOctant() {
    int ArrowOctant = 0;
    int PartyDirection = pParty->_viewYaw & TrigLUT.uDoublePiMask;
    if (PartyDirection <= 1920) ArrowOctant = 6;
    if (PartyDirection < 1664) ArrowOctant = 5;
    if (PartyDirection <= 1408) ArrowOctant = 4;
    if (PartyDirection < 1152) ArrowOctant = 3;
    if (PartyDirection <= 896) ArrowOctant = 2;
    if (PartyDirection < 640) ArrowOctant = 1;
    if (PartyDirection <= 384) ArrowOctant = 0;
    if (PartyDirection < 128 || PartyDirection > 1920) ArrowOctant = 7;
    return ArrowOctant;
}

void GUIWindow_MapBook::showWorldMap(bool show) {
    cancelMM8Note();
    _worldMap = show;
    _worldMapMarker = show ? worldMapMarker() : std::nullopt;
    _worldMapButton->label = show ? kLocalMapLabel : kWorldMapLabel;
}

void GUIWindow_MapBook::drawWorldMap() {
    const WorldMapPage &page = worldMapPage();
    const GameTitle title = engine->gameTitle();
    const bool framed = title == GameTitle::MM8 && engine->config->gameplay.FixMM8WorldMapFrame.value() && !acceptanceRed("map-fit");
    GraphicsImage *background = assets->getIcon(page.background);
    const Sizei mapSize = background->size();
    const Recti canvas = framed ? mm8WorldMapCanvas : Recti(page.position, mapSize);
    const auto project = [framed, mapSize](Pointi point) {
        if (!framed)
            return point;
        return mm8WorldMapCanvas.topLeft() + Pointi(point.x * mm8WorldMapCanvas.w / mapSize.w, point.y * mm8WorldMapCanvas.h / mapSize.h);
    };

    if (title == GameTitle::MM6)
        drawExitButton();
    if (framed)
        render->DrawQuad2D(ui_book_map_background, {0, 0});
    render->DrawQuad2D(background, Recti(Pointi(), mapSize), canvas);
    if (_worldMapMarker && _worldMapMarker->town) {
        const auto [icon, position] = townPortalTownIcon(*_worldMapMarker->town);
        const Recti town(position, icon->size());
        render->DrawQuad2D(icon, Recti(Pointi(), town.size()), Recti(project(town.topLeft()), project(town.bottomRight())));
    }
    if (framed && !acceptanceRed("mapframe", true)) {
        GraphicsImage *frame = assets->getIcon("wormap");
        render->DrawQuad2D(frame, Recti(Pointi(), frame->size()), mm8WorldMapFrame);
    }

    if (title == GameTitle::MM6) {
        render->DrawQuad2D(assets->getIcon("tabexit"), {360, 332}); // The Town Portal page draws the exit tab again over its map.
        drawMM6Tab(mm6::books::kWorldMapTabY, ui_book_button7_on, ui_book_button7_off, true);
    } else if (title == GameTitle::MM8) {
        render->DrawQuad2D(ui_book_button7_off, kMM8WorldMapButton);
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), {555, 445});
        drawMM8BookTabs();
    } else {
        drawExitButton();
        render->DrawQuad2D(ui_book_button7_off, pViewport.topLeft() + kMM7WorldMapTabOff);
    }
    if (_worldMapMarker && !acceptanceRed("map-marker"))
        render->DrawQuad2D(game_ui_minimap_dirs[partyArrowOctant()], project(_worldMapMarker->position) - Pointi(3, 3), colorTable.Red);

    if (engine->_currentLoadedMapId == MAP_INVALID)
        return;
    const std::string &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    if (title == GameTitle::MM6) {
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, mapName, 3, mm6::books::kTitleFrame);
    } else if (title == GameTitle::MM8) {
        DrawText(assets->pFontComic.get(), {220, 460}, ui_book_map_coordinates_color, mapName, Recti(0, 0, 640, 480)); // Where the local map shows the coordinates.
    } else {
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, mapName, 3, pViewport); // Where the Town Portal page has its title.
    }
}

void GUIWindow_MapBook::Update() {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (_mm8EditingNote && keyboard_input_status == WINDOW_INPUT_CONFIRMED)
        controlMM8Note(0);
    else if (_mm8EditingNote && keyboard_input_status == WINDOW_INPUT_NONE)
        cancelMM8Note();
    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == BOOK_WORLD_MAP) {
        pAudioPlayer->playUISound(isMM8 ? kMM8MapButtonSound : SOUND_StartMainChoice02);
        showWorldMap(!_worldMap);
    }
    if (_worldMap) {
        drawWorldMap();
        if (_bookButtonClicked)
            _bookButtonClicked--;
        return; // The local map's buttons do nothing here.
    }
    if (!isMM8)
        drawExitButton();
    auto [minX, maxX] = viewparams->GetMapViewMinMaxX();
    auto [minY, maxY] = viewparams->GetMapViewMinMaxY();

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    if (isMM6) {
        drawMM6Tab(mm6::books::kZoomInTabY, ui_book_button1_on, ui_book_button1_off, isButtonPressed(BOOK_ZOOM_IN) || viewparams->uMapBookMapZoom / 128 >= 12);
        drawMM6Tab(mm6::books::kZoomOutTabY, ui_book_button2_on, ui_book_button2_off, isButtonPressed(BOOK_ZOOM_OUT) || viewparams->uMapBookMapZoom / 128 <= 3);
        drawMM6Tab(mm6::books::kNorthTabY, ui_book_button3_on, ui_book_button3_off, isButtonPressed(BOOK_SCROLL_UP));
        drawMM6Tab(mm6::books::kSouthTabY, ui_book_button4_on, ui_book_button4_off, isButtonPressed(BOOK_SCROLL_DOWN));
        drawMM6Tab(mm6::books::kEastTabY, ui_book_button5_on, ui_book_button5_off, isButtonPressed(BOOK_SCROLL_RIGHT));
        drawMM6Tab(mm6::books::kWestTabY, ui_book_button6_on, ui_book_button6_off, isButtonPressed(BOOK_SCROLL_LEFT));
        drawMM6Tab(mm6::books::kWorldMapTabY, ui_book_button7_on, ui_book_button7_off, isButtonPressed(BOOK_WORLD_MAP));
    } else if (isMM8) {
        render->DrawQuad2D(ui_book_map_background, {0, 0});
        render->DrawQuad2D(_mm8Header, {0, 0}); // 0x4CE4C6
        for (size_t i = 0; i < mm8MapButtons.size(); ++i) {
            const MM8MapButton &button = mm8MapButtons[i];
            std::string_view art = button.up;
            if (isButtonPressed(button.action)) {
                art = button.down;
            } else if (!button.hover.empty() && _mm8Buttons[i]->Contains(mouse->position())) {
                art = button.hover;
            }
            if (!art.empty())
                render->DrawQuad2D(assets->getIcon(art), button.position);
        }
        render->DrawQuad2D(isButtonPressed(BOOK_WORLD_MAP) ? ui_book_button7_off : ui_book_button7_on, kMM8WorldMapButton);
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), {555, 445});
        drawMM8BookTabs();
    } else {
        render->DrawQuad2D(ui_book_map_background, pViewport.topLeft());

        if ((_bookButtonClicked && _bookButtonAction == BOOK_ZOOM_IN) || viewparams->uMapBookMapZoom / 128 >= 12) {
            render->DrawQuad2D(ui_book_button1_off, pViewport.topLeft() + Pointi(408, 2));
        } else {
            render->DrawQuad2D(ui_book_button1_on, pViewport.topLeft() + Pointi(398, 1));
        }

        if ((_bookButtonClicked && _bookButtonAction == BOOK_ZOOM_OUT) || viewparams->uMapBookMapZoom / 128 <= 3) {
            render->DrawQuad2D(ui_book_button2_off, pViewport.topLeft() + Pointi(408, 38));
        } else {
            render->DrawQuad2D(ui_book_button2_on, pViewport.topLeft() + Pointi(398, 38));
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_UP || viewparams->sViewCenterY >= maxY) {
            render->DrawQuad2D(ui_book_button3_off, pViewport.topLeft() + Pointi(408, 113));
        } else {
            render->DrawQuad2D(ui_book_button3_on, pViewport.topLeft() + Pointi(398, 113));
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_DOWN || viewparams->sViewCenterY <= minY) {
            render->DrawQuad2D(ui_book_button4_off, pViewport.topLeft() + Pointi(408, 150));
        } else {
            render->DrawQuad2D(ui_book_button4_on, pViewport.topLeft() + Pointi(399, 150));
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_RIGHT || viewparams->sViewCenterX >= maxX) {
            render->DrawQuad2D(ui_book_button5_off, pViewport.topLeft() + Pointi(408, 188));
        } else {
            render->DrawQuad2D(ui_book_button5_on, pViewport.topLeft() + Pointi(397, 188));
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_LEFT || viewparams->sViewCenterX <= minX) {
            render->DrawQuad2D(ui_book_button6_off, pViewport.topLeft() + Pointi(408, 226));
        } else {
            render->DrawQuad2D(ui_book_button6_on, pViewport.topLeft() + Pointi(397, 226));
        }

        if (isButtonPressed(BOOK_WORLD_MAP)) {
            render->DrawQuad2D(ui_book_button7_off, pViewport.topLeft() + kMM7WorldMapTabOff);
        } else {
            render->DrawQuad2D(ui_book_button7_on, pViewport.topLeft() + kMM7WorldMapTab);
        }
    }

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && isMM8 && _bookButtonAction != BOOK_WORLD_MAP) {
        pAudioPlayer->playUISound(kMM8MapButtonSound); // Also when the press changes nothing.
        switch (_bookButtonAction) { // 0x413871
        case BOOK_ZOOM_IN: viewparams->CenterOnPartyZoomIn(); break;
        case BOOK_ZOOM_OUT: viewparams->CenterOnPartyZoomOut(); break;
        case BOOK_SCROLL_UP: viewparams->MapViewUp(); break;
        case BOOK_SCROLL_DOWN: viewparams->MapViewDown(); break;
        case BOOK_SCROLL_RIGHT: viewparams->MapViewRight(); break;
        case BOOK_SCROLL_LEFT: viewparams->MapViewLeft(); break;
        default: break;
        }
    } else if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES) {
        if (_bookButtonAction == BOOK_ZOOM_IN && viewparams->uMapBookMapZoom / 128 < 12) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->CenterOnPartyZoomIn();
        } else if (_bookButtonAction == BOOK_ZOOM_OUT && viewparams->uMapBookMapZoom / 128 > 3) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->CenterOnPartyZoomOut();
        } else if (_bookButtonAction == BOOK_SCROLL_UP && viewparams->sViewCenterY < maxY) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewUp();
        } else if (_bookButtonAction == BOOK_SCROLL_DOWN && viewparams->sViewCenterY > minY) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewDown();
        } else if (_bookButtonAction == BOOK_SCROLL_RIGHT && viewparams->sViewCenterX < maxX) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewRight();
        } else if (_bookButtonAction == BOOK_SCROLL_LEFT && viewparams->sViewCenterX > minX) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewLeft();
        }
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    if (isMM6) {
        DrawBook_Map_sub(97, 49, 361, 313);
        render->ResetUIClipRect();
        render->DrawQuad2D(ui_book_map_frame, mm6::books::kMapFramePosition);
        if (engine->_currentLoadedMapId != MAP_INVALID)
            DrawTitleText(assets->pFontBookTitle.get(), 0, 12, ui_book_map_title_color, pMapTable->pInfos[engine->_currentLoadedMapId].name, 3, mm6::books::kTitleFrame);
        return;
    }

    if (isMM8) {
        DrawBook_Map_sub(151, 128, 415, 392); // 0x413943
        render->ResetUIClipRect();
        drawMM8Notes();
        if (engine->_currentLoadedMapId != MAP_INVALID)
            DrawTitleText(assets->pFontBookTitle.get(), 0, 0, colorTable.Black, pMapTable->pInfos[engine->_currentLoadedMapId].name, 3, Recti(185, 45, 300, 60)); // 0x413999
        DrawText(assets->pFontComic.get(), {220, 460}, ui_book_map_coordinates_color,
                 localization->format(LSTR_X_D_Y_D, static_cast<int>(pParty->pos.x), static_cast<int>(pParty->pos.y)), Recti(0, 0, 640, 480)); // 0x4139FF
        return;
    }

    render->DrawQuad2D(ui_book_map_frame, {75, 22});
    DrawBook_Map_sub(97, 49, 361, 313);
    render->ResetUIClipRect();


    Recti map_window = pViewport;
    if (engine->_currentLoadedMapId != MAP_INVALID) {
        DrawTitleText(assets->pFontBookTitle.get(), -14, 12, ui_book_map_title_color, pMapTable->pInfos[engine->_currentLoadedMapId].name, 3, map_window);
    }

    auto party_coordinates = localization->format(LSTR_X_D_Y_D, static_cast<int>(pParty->pos.x), static_cast<int>(pParty->pos.y));

    map_window.x = 0;
    DrawTitleText(assets->pFontComic.get(), 0, 320, ui_book_map_coordinates_color, party_coordinates, 0, map_window);
}

//----- (00442955) --------------------------------------------------------
void DrawBook_Map_sub(int tl_x, int tl_y, int br_x, int br_y) {
    // TODO(captainurist): this needs to be merged with GameUI_DrawMinimap

    const int zoom = engine->gameTitle() == GameTitle::MM8 ?
        mm8::effectiveMapNoteZoom(viewparams->uMapBookMapZoom, uCurrentlyLoadedLevelType == LEVEL_INDOOR) : viewparams->uMapBookMapZoom;
    Vec2i screenCenter((tl_x + br_x) / 2, (tl_y + br_y) / 2);

    render->SetUIClipRect(Recti(tl_x, tl_y, br_x - tl_x, br_y - tl_y));

    Vec2f center(viewparams->sViewCenterX, viewparams->sViewCenterY);

    if (viewparams->uMapBookMapZoom == 384)
        center = Vec2f(viewparams->indoor_center_x, viewparams->indoor_center_y);

    if (uCurrentlyLoadedLevelType != LEVEL_INDOOR) {  // outdoors
        int screenWidth = br_x - tl_x + 1;
        int screenHeight = br_y - tl_y + 1;

        int loc_power = std::countr_zero(static_cast<unsigned int>(viewparams->location_minimap->width()));
        int scale_increment = (1 << (loc_power + 16)) / zoom;
        double MapSizeScale = (double)(1 << (16 - loc_power));
        int stepX_r_resets =
            (unsigned int)(int64_t)
            ((double)(center.x - maxPartyAxisDistance / (zoom / 384) + 32768) / MapSizeScale) << 16;
        int stepY_r = (int)(int64_t)
            ((double)(-center.y - maxPartyAxisDistance / (zoom / 384) + 32768) / MapSizeScale) << 16;
        int scaled_posY = stepY_r >> 16;

        // TODO(captainurist): function-local static that owns a texture, make it a member.
        static std::unique_ptr<GraphicsImage> minimaptemp;

        RgbaImage minimapImage = RgbaImage::solid(Color(), screenWidth, screenHeight);
        Color *minitempix = minimapImage.pixels().data();
        const Color *minimap_pixels = viewparams->location_minimap->rgba().pixels().data();
        int textr_width = viewparams->location_minimap->width();

        // nearest neiborhood scaling
        // if (texture8_data)
        // TODO(pskelton): stretch texture dont scale it
        {
            for (unsigned i = 0; i < screenHeight; ++i) {
                int map_tile_Y = (scaled_posY - 80) / 4;
                int stepX_r = stepX_r_resets;
                for (unsigned j = 0; j < screenWidth; ++j) {
                    int scaled_posX = stepX_r >> 16;
                    int map_tile_X = (scaled_posX - 80) / 4;
                    if (!pOutdoor->IsMapCellFullyRevealed(map_tile_X, map_tile_Y)) {
                        if (pOutdoor->IsMapCellPartiallyRevealed(map_tile_X,
                            map_tile_Y)) {
                            if (!((i + screenCenter.x + j) % 2)) {
                                minitempix[j + i * screenWidth] = colorTable.GrayBlack;
                            } else {
                                minitempix[j + i * screenWidth] = minimap_pixels[scaled_posX + scaled_posY * textr_width];
                            }
                        } else {
                            minitempix[j + i * screenWidth] = colorTable.Black;
                        }
                    } else {
                        minitempix[j + i * screenWidth] = minimap_pixels[scaled_posX + scaled_posY * textr_width];
                    }
                    stepX_r += scale_increment;
                }
                stepY_r += scale_increment;
                scaled_posY = stepY_r >> 16;
            }
        }

        minimaptemp = GraphicsImage::Create(std::move(minimapImage));
        render->DrawQuad2D(minimaptemp.get(), {tl_x, tl_y});
    } else {  // indoors
        if (!pIndoor->mapOutlines.empty()) {
            render->BeginLines2D();
            for (unsigned i = 0; i < pIndoor->mapOutlines.size(); ++i) {
                BLVMapOutline *pOutline = &pIndoor->mapOutlines[i];

                if (pIndoor->faces[pOutline->uFace1ID].Visible() &&
                    pIndoor->faces[pOutline->uFace2ID].Visible()) {
                    if (pIndoor->faces[pOutline->uFace1ID].attributes & FACE_SeenByParty ||
                        pIndoor->faces[pOutline->uFace2ID].attributes & FACE_SeenByParty) {
                        pOutline->uFlags = pOutline->uFlags | 1;
                        pIndoor->_visible_outlines[i >> 3] |= 1 << (7 - i % 8);

                        Vec2f Vert1 = (pIndoor->vertices[pOutline->uVertex1ID].xy() - center) / 65536.0f;
                        Vec2f Vert2 = (pIndoor->vertices[pOutline->uVertex2ID].xy() - center) / 65536.0f;

                        Vert1.y = -Vert1.y;
                        Vert2.y = -Vert2.y;

                        Vec2i linea = screenCenter + (Vert1 * zoom).toInt();
                        Vec2i lineb = screenCenter + (Vert2 * zoom).toInt();

                        render->RasterLine2D(linea, lineb, colorTable.Black);
                    }
                }
            }
            render->EndLines2D();
        }
    }

    // Direction arrow drawing
    int ArrowXPos = (pParty->pos.x - center.x) * zoom / 65536.0f + screenCenter.x - 3;
    int ArrowYPos = screenCenter.y - ((pParty->pos.y - center.y) * zoom / 65536.0f) - 3;
    bool DrawArrow = 1;

    if (ArrowXPos >= (signed int)tl_x) {
        if (ArrowXPos > (signed int)br_x) {
            if ((signed int)(ArrowXPos - 3) > (signed int)br_x) DrawArrow = 0;
            ArrowXPos = br_x;
        }
    } else {
        if ((signed int)(ArrowXPos + 3) < (signed int)tl_x) DrawArrow = 0;
        ArrowXPos = tl_x;
    }

    if (ArrowYPos >= (signed int)tl_y) {
        if (ArrowYPos > br_y) {
            if ((ArrowYPos - 3) > br_y) DrawArrow = 0;
            ArrowYPos = br_y;
        }
    } else {
        if ((ArrowYPos + 3) < (signed int)tl_y) DrawArrow = 0;
        ArrowYPos = tl_y;
    }

    if (DrawArrow == 1)
        render->DrawQuad2D(game_ui_minimap_dirs[partyArrowOctant()], {ArrowXPos, ArrowYPos}, colorTable.Red);

    if (!pLevelDecorations.empty()) {
        render->BeginLines2D();
        for (unsigned i = 0; i < (signed int)pLevelDecorations.size(); ++i) {
            if (pLevelDecorations[i].uFlags & LEVEL_DECORATION_VISIBLE_ON_MAP) {
                Vec2f decPos = (pLevelDecorations[i].vPosition.xy() - center) / 65536.0f;
                decPos.y = -decPos.y;

                Vec2i screenPos = screenCenter + (decPos * zoom).toInt();

                if (zoom > 512) {
                    render->RasterLine2D(screenPos + Pointi(-1, -1), screenPos + Pointi(-1, 1), colorTable.White);
                    render->RasterLine2D(screenPos + Pointi(0, -1), screenPos + Pointi(0, 1), colorTable.White);
                    render->RasterLine2D(screenPos + Pointi(1, -1), screenPos + Pointi(1, 1), colorTable.White);
                } else {
                    render->RasterLine2D(screenPos, screenPos, colorTable.White);
                }
            }
        }
        render->EndLines2D();
    }
}

std::string GetMapBookHintText(int mouse_x, int mouse_y) {
    if (auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get()); map && map->showsWorldMap())
        return {};
    if (engine->gameTitle() == GameTitle::MM8) {
        if (auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get())) {
            if (const std::string note = map->mm8NoteHint({mouse_x, mouse_y}); !note.empty())
                return note;
        }
    }
    int v20 = viewparams->sViewCenterX;
    int v21 = viewparams->sViewCenterY;
    if (viewparams->uMapBookMapZoom == 384) {
        v20 = viewparams->indoor_center_x;
        v21 = viewparams->indoor_center_y;
    }

    unsigned int pX = mouse_x;
    unsigned int pY = mouse_y;
    const Pointi mapCenter = engine->gameTitle() == GameTitle::MM8 ? (acceptanceRed("book-hint") ? Pointi(229, 181) : mm8NoteCanvas.center()) : Pointi(229, 181); // MM8-Rel.exe 0x44231C.

    double v0 = 1.0 / (float)((signed int)viewparams->uMapBookMapZoom * 0.000015258789);

    int global_coord_X = (int64_t)(((double)pX - mapCenter.x) * v0 + (double)v20);
    int global_coord_Y = (int64_t)((double)v21 - ((double)pY - mapCenter.y) * v0);

    std::string result;

    int map_tile_X = std::abs(global_coord_X + maxPartyAxisDistance) / 512;
    int map_tile_Y = std::abs(global_coord_Y - maxPartyAxisDistance) / 512;
    if (pOutdoor->IsMapCellFullyRevealed(map_tile_X, map_tile_Y) &&
        uCurrentlyLoadedLevelType == LEVEL_OUTDOOR &&
        !pOutdoor->pBModels.empty()) {
        for (BSPModel &model : pOutdoor->pBModels) {
            if (Vec2i((int)model.boundingCenter.x - global_coord_X,
                      (int)model.boundingCenter.y - global_coord_Y).length() < model.boundingRadius) {
                for (int faceId : model.faces) {
                    BLVFace &face = pOutdoor->faces[faceId];
                    if (face.eventId) {
                        if (!(face.attributes & FACE_EVENT_IS_HINT)) {
                            std::string hintString = getEventHintString(face.eventId);
                            if (!hintString.empty()) {
                                result = hintString;
                            }
                        }
                    }
                }
                if (engine->gameTitle() == GameTitle::MM8 && !result.empty())
                    return result; // MM8-Rel.exe 0x4424C8 stops at the first model with a hint, the last of its faces' hints wins.
            }
        }
    }

    return result;
}
