#include "UITransition.h"

#include <cstdlib>
#include <memory>
#include <utility>
#include <string>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8TransitionRules.h"
#include "Engine/Evt/Processor.h"
#include "Engine/AssetsManager.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Tables/TransitionTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Io/Mouse.h"

#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

GraphicsImage *transition_ui_icon = nullptr;

/**
 * all locations which should have special tranfer message:
 * dragon caves, markham, bandit cave, haunted mansion,
 * barrow 7, barrow 9, barrow 10, setag tower,
 * wromthrax cave, toberti, hidden tomb
 * TODO(Nik-RE-dev): Use location enums here.
 */
std::array<std::string, 11> specialTransferMessageLocationNames = {
    "mdt12.blv", "d18.blv",   "mdt14.blv", "d37.blv",
    "mdk01.blv", "mdt01.blv", "mdr01.blv", "mdt10.blv",
    "mdt09.blv", "mdt15.blv", "mdt11.blv"};

/**
 * @offset 0x444810
 * @return Index of special transfer message, 0 otherwise
 */
int getSpecialTransferMessageIndex(std::string_view locationName) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::specialTransitionString(mm8::transitionRules(), locationName);
    for (unsigned i = 0; i < specialTransferMessageLocationNames.size(); ++i)
        if (ascii::noCaseEquals(locationName, specialTransferMessageLocationNames[i]))
            return i + 1;
    return 0;
}

GUIWindow_Transition::GUIWindow_Transition(WindowType windowType, ScreenType screenType) : GUIWindow(windowType, {0, 0}, render->GetRenderDimensions()) {
    gameTimer->setPaused(true);

    if (engine->gameTitle() != GameTitle::MM6)
        _dialogueBackground = dialogueBackground(pParty->alignment);
    prev_screen_type = current_screen_type;
    current_screen_type = screenType;
}

void GUIWindow_Transition::createButtons(const std::string &okHint, const std::string &cancelHint, UIMessageType confirmMsg, UIMessageType cancelMsg) {
    this->sHint = okHint;

    if (engine->gameTitle() == GameTitle::MM8) {
        // Native transition widgets: MM8-Rel.exe 0x4D366D..0x4D38CE (indoor and border dialogs).
        const auto button = [&](const char *id, Pointi position, UIMessageType message, InputAction action,
            const std::string &hint, const char *normal, const char *pressed, const char *hover) {
            auto *up = assets->getLocalizedIcon(normal);
            return CreateButton(id, position, {up->width() - 1, up->height() - 1}, BUTTON_TYPE_NORMAL, 0,
                message, 0, action, hint, {assets->getLocalizedIcon(pressed), up, assets->getLocalizedIcon(hover)});
        };
        pBtn_YES = button("Transition_Yes", {516, 391}, confirmMsg, INPUT_ACTION_TRANSITION_YES,
            okHint, "c_ok_up", "c_ok_dn", "c_ok_ht");
        pBtn_ExitCancel = button("Transition_No", {516, 431}, cancelMsg, INPUT_ACTION_TRANSITION_NO,
            cancelHint, "c_close_up", "c_close_dn", "c_close_ht");
    } else {
        pBtn_ExitCancel = CreateButton("Transition_No", {556, 445}, {75, 33}, BUTTON_TYPE_NORMAL, 0, cancelMsg, 0, INPUT_ACTION_TRANSITION_NO, cancelHint, {ui_buttdesc2});
        pBtn_YES = CreateButton("Transition_Yes", {476, 445}, {75, 33}, BUTTON_TYPE_NORMAL, 0, confirmMsg, 0, INPUT_ACTION_TRANSITION_YES, okHint, {ui_buttyes2});
    }
    CreateButton({pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]}, {63, 73}, BUTTON_TYPE_NORMAL, 0, confirmMsg, 1, INPUT_ACTION_INTERACT, okHint);
    CreateButton({8, 8}, {460, 344}, BUTTON_TYPE_NORMAL, 0, confirmMsg, 1, INPUT_ACTION_INVALID, okHint);
}

GUIWindow_Transition::~GUIWindow_Transition() {
    // -----------------------------------------
    // 0041C26A void GUIWindow::Release --- part
    // pVideoPlayer->Unload();
    current_screen_type = prev_screen_type;
}

GUIWindow_Travel::GUIWindow_Travel() : GUIWindow_Transition(WINDOW_TRAVEL, SCREEN_CHANGE_LOCATION) {
    std::string hint;

    transition_ui_icon = assets->getIcon("outside");

    if (engine->_currentLoadedMapId != MAP_INVALID) {
        hint = localization->format(LSTR_LEAVE_S, pMapTable->pInfos[engine->_currentLoadedMapId].name);
    } else {
        hint = localization->str(LSTR_EXIT_DIALOGUE);
    }

    if (engine->gameTitle() == GameTitle::MM6) {
        initializeMM6(hint);
        return;
    }

    createButtons(hint, localization->str(LSTR_STAY_IN_THIS_AREA), UIMSG_OnTravelByFoot, UIMSG_CancelTravelByFoot);
}

static void drawTransitionButtons() {
    if (engine->gameTitle() == GameTitle::MM8) {
        for (GUIButton *button : {pBtn_YES, pBtn_ExitCancel})
            render->DrawQuad2D(button->vTextures[button->Contains(mouse->position()) ? 2 : 1], button->rect.topLeft());
    } else {
        render->DrawQuad2D(dialogue_ui_x_x_u, {556, 451});
        render->DrawQuad2D(dialogue_ui_x_ok_u, {476, 451});
    }
}

void GUIWindow_Travel::Update() {
    if (engine->gameTitle() == GameTitle::MM6) {
        updateMM6();
        return;
    }

    MapId destinationMap = pOutdoor->getTravelDestination(pParty->pos.x, pParty->pos.y).map();

    if (_dialogueBackground)
        render->DrawQuad2D(_dialogueBackground, {477, 0});
    if (game_ui_right_panel_frame)
        render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});
    render->DrawQuad2D(transition_ui_icon, {pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]});
    drawTransitionButtons();
    if (destinationMap != MAP_INVALID) {
        Recti travel_window = pPrimaryWindow->frameRect;
        travel_window.x = 493;
        travel_window.w = 126;
        DrawTitleText(assets->pFontCreate.get(), 0, 4, colorTable.White, pMapTable->pInfos[destinationMap].name, 3, travel_window);
        travel_window.x = SIDE_TEXT_BOX_POS_X;
        travel_window.w = SIDE_TEXT_BOX_WIDTH;

        std::string str;
        if (getTravelTime() == 1) {
            str = localization->format(LSTR_IT_WILL_TAKE_D_DAY_TO_CROSS_TO_S, 1, pMapTable->pInfos[destinationMap].name);
        } else {
            str = localization->format(LSTR_IT_WILL_TAKE_D_DAYS_TO_TRAVEL_TO_S, getTravelTime(), pMapTable->pInfos[destinationMap].name);
        }
        str += "\n \n";
        str += localization->format(LSTR_DO_YOU_WISH_TO_LEAVE_S_1, pMapTable->pInfos[engine->_currentLoadedMapId].name);

        DrawTitleText(assets->pFontCreate.get(), 0, (212 - assets->pFontCreate->CalcTextHeight(str, travel_window.w, 0)) / 2 + 101, colorTable.White, str, 3, travel_window);
    }
}

static bool isMM8StillTransition(HouseId house) {
    return engine->gameTitle() == GameTitle::MM8 && house != HOUSE_INVALID &&
        houseTable[house].uAnimationID == mm8::transitionRules().stillAnimation;
}

//----- (00444839) --------------------------------------------------------
GUIWindow_IndoorEntryExit::GUIWindow_IndoorEntryExit(HouseId transitionHouse, unsigned exit_pic_id, const MapDestination &destination, std::string_view locationName,
                                                     EvtContinuation continuation)
    : GUIWindow_IndoorEntryExit(transitionHouse, exit_pic_id, destination, locationName, continuation, claimNpcContinuation(continuation)) {}

std::unique_ptr<MM8NpcTopicContinuationOwner> GUIWindow_IndoorEntryExit::claimNpcContinuation(const EvtContinuation &continuation) {
    if (!continuation.context.mm8NpcTopic)
        return nullptr;
    auto owner = std::unique_ptr<MM8NpcTopicContinuationOwner>(
        new MM8NpcTopicContinuationOwner(continuation, MM8NpcTopicContinuationOwner::Surface::ENTRY_EXIT));
    if (!owner->valid())
        throw Exception("MM8 NPC transition has no current pending continuation owner");
    return owner;
}

GUIWindow_IndoorEntryExit::GUIWindow_IndoorEntryExit(HouseId transitionHouse, uint32_t exit_pic_id, const MapDestination &destination,
    std::string_view locationName, EvtContinuation continuation, std::unique_ptr<MM8NpcTopicContinuationOwner> owner)
    : GUIWindow_Transition(WINDOW_INDOOR_ENTRY_EXIT, SCREEN_INPUT_BLV), _destination(destination), _continuation(continuation), _mm8NpcOwner(std::move(owner)) {
    std::string hint;

    _transitionStringId = std::to_underlying(transitionHouse); // TODO(Nik-RE-dev): is this correct?

    _mapName = locationName;

    if (engine->gameTitle() == GameTitle::MM6) {
        initializeMM6(transitionHouse, exit_pic_id);
        return;
    }

    transition_ui_icon = assets->getIcon(pHouse_ExitPictures[exit_pic_id]);

    // animation or special transfer message
    if (transitionHouse != HOUSE_INVALID || getSpecialTransferMessageIndex(locationName)) {
        // TODO(Nik-RE-dev): if message is special then no video when entering indoor?
        if (!getSpecialTransferMessageIndex(locationName) && !isMM8StillTransition(transitionHouse))
            pMediaPlayer->OpenHouseMovie(houseAnimation(houseTable[transitionHouse].uAnimationID).video_name, 1);

        std::string destMap = std::string(locationName);
        if (locationName[0] == '0') {
            destMap = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        }
        if (pMapTable->GetMapInfo(destMap) != MAP_INVALID) {
            hint = localization->format(LSTR_ENTER_S, pMapTable->pInfos[pMapTable->GetMapInfo(destMap)].name);
        } else {
            hint = localization->str(LSTR_EXIT_DIALOGUE);
            playHouseSound(transitionHouse, HOUSE_SOUND_GENERAL_GREETING);
        }
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR && pParty->hasActiveCharacter() && pParty->GetRedOrYellowAlert())
            pParty->activeCharacter().playReaction(SPEECH_LEAVE_DUNGEON);
        if (getSpecialTransferMessageIndex(locationName))
            _transitionStringId = getSpecialTransferMessageIndex(locationName);
    } else if (!getSpecialTransferMessageIndex(locationName)) { // transfer to outdoors - no special message
        if (engine->_currentLoadedMapId != MAP_INVALID) {
            hint = localization->format(LSTR_LEAVE_S, pMapTable->pInfos[engine->_currentLoadedMapId].name);
        } else {
            hint = localization->str(LSTR_EXIT_DIALOGUE);
        }
        playHouseSound(transitionHouse, HOUSE_SOUND_GENERAL_GREETING);
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR && pParty->hasActiveCharacter() && pParty->GetRedOrYellowAlert())
            pParty->activeCharacter().playReaction(SPEECH_LEAVE_DUNGEON);
    }

    createButtons(hint, localization->str(LSTR_CANCEL), UIMSG_OnIndoorEntryExit, UIMSG_CancelIndoorEntryExit);
}

GUIWindow_IndoorEntryExit::~GUIWindow_IndoorEntryExit() = default;

std::unique_ptr<MM8NpcTopicContinuationOwner> GUIWindow_IndoorEntryExit::takeNpcContinuationOwner() {
    return std::move(_mm8NpcOwner);
}

void GUIWindow_IndoorEntryExit::Update() {
    if (engine->gameTitle() == GameTitle::MM6) {
        updateMM6();
        return;
    }

    if (_dialogueBackground)
        render->DrawQuad2D(_dialogueBackground, {477, 0});
    render->DrawQuad2D(game_ui_evtnpc, {pNPCPortraits_x[0][0] - 4, pNPCPortraits_y[0][0] - 4});
    if (engine->gameTitle() != GameTitle::MM8)
        render->DrawQuad2D(transition_ui_icon, {pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]});
    if (game_ui_right_panel_frame)
        render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});
    if (engine->gameTitle() == GameTitle::MM8) // Native 0x4429D5 draws the icon after the full panel frame.
        render->DrawQuad2D(transition_ui_icon, {pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]});
    drawTransitionButtons();

    MapId map_id = engine->_currentLoadedMapId;
    if ((pMovie_Track || getSpecialTransferMessageIndex(_mapName) || isMM8StillTransition(static_cast<HouseId>(_transitionStringId))) &&
        (engine->gameTitle() != GameTitle::MM8 || !_mapName.starts_with('0'))) {
        map_id = pMapTable->GetMapInfo(_mapName);
    }

    Recti transition_window = pPrimaryWindow->frameRect;
    transition_window.x = 493;
    transition_window.w = 126;
    DrawTitleText(assets->pFontCreate.get(), 0, 5, colorTable.White, pMapTable->pInfos[map_id].name, 3, transition_window);
    transition_window.x = SIDE_TEXT_BOX_POS_X;
    transition_window.w = SIDE_TEXT_BOX_WIDTH;

    if (_transitionStringId) {
        unsigned int vertMargin = (212 - assets->pFontCreate->CalcTextHeight(pTransitionStrings[_transitionStringId], transition_window.w, 0)) / 2 + 101;
        DrawTitleText(assets->pFontCreate.get(), 0, vertMargin, colorTable.White, pTransitionStrings[_transitionStringId], 3, transition_window);
    } else if (map_id != MAP_INVALID) {
        std::string str = localization->format(LSTR_DO_YOU_WISH_TO_LEAVE_S_2, pMapTable->pInfos[map_id].name);
        unsigned int vertMargin = (212 - assets->pFontCreate->CalcTextHeight(str, transition_window.w, 0)) / 2 + 101;
        DrawTitleText(assets->pFontCreate.get(), 0, vertMargin, colorTable.White, str, 3, transition_window);
    } else {
        MM_ERROR("Troubles in da house");
    }
}
