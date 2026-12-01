#include "MM8SessionPersistence.h"

#include <exception>
#include <string>

#include "Arcomage/Arcomage.h"
#include "Engine/AttackList.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Logger/Logger.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"

static void requireSessionBoundary(mm8::SessionSaveBoundary boundary) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || engine->_mm8SessionRestore ||
        engine->config->debug.NoActors.value() || engine->config->debug.NoDecorations.value() ||
        !pParty || !gameTimer || !pPartyActionQueue || !pTurnEngine || !engine->_messageQueue ||
        engine->_currentLoadedMapId == MAP_INVALID || engine->_pendingTransition ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw Exception("MM8 save requires a settled loaded world");
    if (isCurrentMapArena())
        throw Exception("MM8 cannot save in the Arena");
    if (pPartyActionQueue->uNumActions || CastSpellInfoHelpers::hasPendingSpellCastForSave() || pGUIWindow_CastTargetedSpell ||
        IsEnchantingInProgress || enchantingActiveCharacter != -1 || AfterEnchClickEventId != UIMSG_0 ||
        engine->_messageQueue->hasPendingForSave() || pParty->bTurnBasedModeOn || gameTimer->isTurnBased() ||
        pTurnEngine->turn_stage != TE_NONE || !pTurnEngine->pQueue.empty() || (pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS) ||
        currentRestType != REST_NONE || remainingRestTime != 0_ticks || !attackList.empty() ||
        (pArcomageGame && pArcomageGame->_gameInProgress))
        throw Exception("MM8 save cannot capture an unfinished action");
    if (boundary == mm8::SessionSaveBoundary::QuickInput) {
        if (gameTimer->isPaused() || current_screen_type != SCREEN_GAME || pDialogueWindow || pGUIWindow_CurrentChest || pGUIWindow_CurrentMenu)
            throw Exception("MM8 quick save requires settled game input");
    } else if (boundary == mm8::SessionSaveBoundary::PausedSaveMenu) {
        if (!gameTimer->isPaused() || current_screen_type != SCREEN_SAVEGAME || !pGUIWindow_CurrentMenu ||
            pGUIWindow_CurrentMenu->eWindowType != WINDOW_SAVE || pGUIWindow_CurrentMenu->keyboard_input_status != WINDOW_INPUT_NONE)
            throw Exception("MM8 manual save requires the idle Save menu");
    } else if (boundary != mm8::SessionSaveBoundary::BeforeTransition) {
        throw Exception("Unknown MM8 save boundary");
    }
}

bool mm8::saveSession(std::string_view slot, std::string_view title, SessionSaveBoundary boundary) {
    try {
        const auto profile = startupSessionProfile();
        if (!profile)
            throw Exception("MM8 saving requires an isolated native session profile");
        requireSessionBoundary(boundary);
        const auto &resources = engine->_mm8SessionResources->view();
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, mapName, title, dates};
        const auto retained = retainMM8SessionPacket(*pParty);
        const auto packet = retained ? captureMM8RetainedSession(source, resources, *retained) : captureMM8FreshSession(source, resources);
        Blob bytes;
        serialize(packet, &bytes);
        const MM8StagedSession staged(bytes, resources);
        MM8SessionBackingCommit receipt(*pParty, staged);
        std::string selection(slot); // Allocate success metadata before durable publication.
        writeSessionFile(GameTitle::MM8, *profile, slot,
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources);
        if (!receipt.commit())
            throw Exception("MM8 save bytes were written but the live session changed before receipt publication");
        if (boundary != SessionSaveBoundary::BeforeTransition)
            engine->_lastLoadedSaveFileName.swap(selection);
        return true;
    } catch (const std::exception &error) {
        MM_WARNING("MM8 save refused: {}", error.what());
        if (engine && engine->_statusBar)
            engine->_statusBar->setEvent("MM8 save could not be confirmed.");
        return false;
    }
}

bool mm8::loadSession(std::string_view slot) {
    try {
        const auto profile = startupSessionProfile();
        if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !profile)
            throw Exception("MM8 loading requires an isolated native session profile and matching resources");
        const auto &resources = engine->_mm8SessionResources->view();
        const auto candidate = readSessionFile(GameTitle::MM8, *profile, slot, resources);
        if (!candidate)
            throw Exception("MM8 save slot does not exist");
        Blob bytes;
        serialize(candidate->session->originalPacket(), &bytes);
        beginSessionRestore(bytes, resources, slot);
        return true;
    } catch (const std::exception &error) {
        if (engine && engine->_mm8SessionRestore)
            abandonSessionRestore();
        MM_WARNING("MM8 load refused: {}", error.what());
        if (engine && engine->_statusBar)
            engine->_statusBar->setEvent("MM8 save could not be loaded.");
        return false;
    }
}
