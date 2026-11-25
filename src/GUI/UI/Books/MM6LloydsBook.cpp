#include "MM6LloydsBook.h"

#include <cassert>
#include <string>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Timer.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/Books/MM6BookLayout.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

GUIWindow_MM6LloydsBook::GUIWindow_MM6LloydsBook(Pid caster) : _caster(caster), _cast(mm6::pendingLloydsBeaconCast()) {
    eWindowType = WINDOW_LLOYDS_BEACON;
    assert(caster.id() >= 0 && caster.id() < pParty->pCharacters.size());
    Character &character = pParty->pCharacters[caster.id()];
    _slots = mm6::lloydsBeaconSlots(character.pActiveSkills[SKILL_WATER].mastery());
    character.cleanupBeacons();
    _background = assets->getIcon("lb_pl_bg");
    _recallBackground = assets->getIcon("lb_go_bg");
    _border = assets->getIcon("lb_bordr");
    CreateButton("LloydsBook_Set", {415, 13}, {49, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_LloydBookFlipButton, 0, INPUT_ACTION_INVALID,
                 localization->str(LSTR_SET_BEACON));
    CreateButton("LloydsBook_Recall", {415, 48}, {49, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_LloydBookFlipButton, 1, INPUT_ACTION_INVALID,
                 localization->str(LSTR_RECALL_BEACON));
    for (int slot = 0; slot < _slots; slot++)
        CreateButton(fmt::format("LloydsBook_Slot{}", slot), mm6::lloydsBeaconSlotPosition(slot), {91, 67}, BUTTON_TYPE_NORMAL,
                     UIMSG_HintBeaconSlot, UIMSG_InstallOrRecallBeacon, slot);
}

void GUIWindow_MM6LloydsBook::Update() {
    drawExitButton();
    render->DrawQuad2D(_recalling ? _recallBackground : _background, {47, 16});
    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White,
                  localization->str(_recalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON), 3, mm6::books::kTitleFrame);
    const Character &character = pParty->pCharacters[_caster.id()];
    for (int slot = 0; slot < _slots; slot++) {
        const auto &beacon = character.vBeacons[slot];
        if (_recalling && !beacon)
            continue;
        const Pointi position = mm6::lloydsBeaconSlotPosition(slot);
        Recti textFrame(position, Sizei(92, 68));
        render->DrawQuad2D(_border, mm6::lloydsBeaconFramePosition(slot));
        if (beacon) {
            render->DrawQuad2D(beacon->image.get(), position);
            const std::string &map = pMapTable->pInfos[beacon->mapId].name;
            const int height = assets->pFontBookLloyds->CalcTextHeight(map, textFrame.w, 0);
            textFrame.y -= 6 + height;
            DrawTitleText(assets->pFontBookLloyds.get(), 0, 0, colorTable.Black, map, 3, textFrame);
            const CivilDuration left = (beacon->uBeaconTime - pParty->GetPlayingTime()).toCivilDuration();
            std::string label;
            if (left.days > 0) {
                label = fmt::format("{} {}", left.days, localization->str(left.days == 1 ? LSTR_DAY_CAPITALIZED : LSTR_DAYS));
            } else if (left.hours > 0) {
                label = fmt::format("{} {}", left.hours, localization->str(left.hours == 1 ? LSTR_HOUR : LSTR_HOURS));
            } else {
                label = fmt::format("{} {}", left.minutes, localization->str(left.minutes == 1 ? LSTR_MINUTE : LSTR_MINUTES));
            }
            textFrame.y = position.y + 72;
            DrawTitleText(assets->pFontBookLloyds.get(), 0, 0, colorTable.Black, label, 3, textFrame);
        } else {
            const std::string &label = localization->str(LSTR_AVAILABLE);
            const int height = assets->pFontBookLloyds->CalcTextHeight(label, textFrame.w, 0);
            DrawTitleText(assets->pFontBookLloyds.get(), 0, (68 - height) / 2, colorTable.Black, label, 3, textFrame);
        }
    }
}

void GUIWindow_MM6LloydsBook::flipButtonClicked(bool recalling) {
    _recalling = recalling;
    pAudioPlayer->playUISound(recalling ? SOUND_TurnPage2 : SOUND_TurnPage1);
}

void GUIWindow_MM6LloydsBook::hintBeaconSlot(int slot) {
    assert(slot >= 0 && slot < _slots);
    const auto &beacon = pParty->pCharacters[_caster.id()].vBeacons[slot];
    if (!beacon)
        return;
    if (_recalling) {
        engine->_statusBar->setPermanent(LSTR_RECALL_TO_S, pMapTable->pInfos[beacon->mapId].name);
    } else {
        engine->_statusBar->setPermanent(LSTR_SET_S_OVER_S, pMapTable->pInfos[engine->_currentLoadedMapId].name,
                                         pMapTable->pInfos[beacon->mapId].name);
    }
}

void GUIWindow_MM6LloydsBook::installOrRecallBeacon(int slot) {
    assert(slot >= 0 && slot < _slots);
    Character &character = pParty->pCharacters[_caster.id()];
    if (_recalling && !character.vBeacons[slot])
        return;
    const bool crossMap = _recalling && character.vBeacons[slot]->mapId != engine->_currentLoadedMapId;
    if (crossMap && engine->config->gameplay.FixTravelSpells.value())
        autoSave();
    character.SpendMana(_cast.mana);
    if (pParty->bTurnBasedModeOn) {
        pParty->pTurnBasedCharacterRecoveryTimes[_caster.id()] = _cast.recovery;
        character.SetRecoveryTime(_cast.recovery);
        pTurnEngine->ApplyPlayerAction();
    } else {
        character.SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * _cast.recovery);
    }
    pAudioPlayer->playSpellSound(SPELL_WATER_LLOYDS_BEACON, false, SOUND_MODE_UI);
    if (_recalling) {
        const LloydBeacon beacon = *character.vBeacons[slot];
        if (crossMap) {
            if (!engine->config->gameplay.FixTravelSpells.value())
                autoSave();
            onMapLeave();
            mm6::leaveMap(beacon.mapId);
            engine->_pendingTransition = MapDestination(beacon.mapId, PartyPlacement(beacon._partyPos, beacon._partyViewYaw, beacon._partyViewPitch, 0));
            engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
            uGameState = GAME_STATE_CHANGE_LOCATION;
        } else {
            mm6::travelTo(beacon.mapId, beacon._partyPos, beacon._partyViewYaw, beacon._partyViewPitch);
        }
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
    } else {
        character.setBeacon(slot, _cast.duration);
        engine->_messageQueue->addMessageNextFrame(UIMSG_CloseAfterInstallBeacon, 0, 0);
    }
}
