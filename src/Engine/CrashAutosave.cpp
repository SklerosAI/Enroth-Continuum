#include "CrashAutosave.h"

#include <atomic>
#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <string_view>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM6/MM6Finale.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Library/Logger/Logger.h"
#include "Library/StackTrace/BoundedCrashAction.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

static constexpr std::string_view crashAutosaveStem = "crashsave";

static std::atomic<bool> crashAutosaveEnabled = false;
static std::atomic<bool> crashAutosaveInProgress = false;
static_assert(std::atomic<bool>::is_always_lock_free);

std::string crashAutosaveTitle() {
    return fmt::format("(!) {}", localization->str(LSTR_AUTOSAVE));
}

std::string crashAutosaveFileName() {
    const std::string_view extension = engine->gameTitle() == GameTitle::MM6 ? "ec6" : engine->gameTitle() == GameTitle::MM8 ? "mm8" : "mm7";
    return fmt::format("{}.{}", crashAutosaveStem, extension);
}

bool isCrashAutosaveSlot(std::string_view fileName) {
    for (std::string_view extension : {".mm7", ".ec6", ".mm8"})
        if (ascii::noCaseEquals(fileName, fmt::format("{}{}", crashAutosaveStem, extension)))
            return true;
    return false;
}

void setCrashAutosaveEnabled(bool enabled) {
    crashAutosaveEnabled.store(enabled);
}

/**
 * @return                              Whether the party is in play on a loaded map, the screen an autosave or a quick
 *                                      save is taken from. Menus, houses, dialogues, the Arena, map changes and loads
 *                                      are not.
 */
static bool isOnSavableScreen() {
    return engine && pParty && gameTimer && pMapTable && uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME &&
           !pGUIWindow_CurrentMenu && !engine->_pendingTransition && !(engineFlags & ENGINE_LOADING_SAVEGAME) &&
           engine->_currentLoadedMapId != MAP_INVALID && (uCurrentlyLoadedLevelType == LEVEL_INDOOR || uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) &&
           !isCurrentMapArena();
}

static CrashAutosaveOutcome saveCurrentTitle(const std::string &fileName) {
    if (engine->gameTitle() == GameTitle::MM6) {
        if (mm6::isHiveFinaleUnderway())
            return CRASH_AUTOSAVE_SKIPPED;
        switch (mm6::saveSessionSlot(fileName, crashAutosaveStoredTitle, mm6::V5FirstMapCaptureBoundary::SettledInput).outcome) {
        case mm6::MANUAL_SAVE_COMMITTED: return CRASH_AUTOSAVE_WRITTEN;
        case mm6::MANUAL_SAVE_REFUSED: return CRASH_AUTOSAVE_SKIPPED;
        default: return CRASH_AUTOSAVE_FAILED;
        }
    }
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::saveSession(fileName, crashAutosaveStoredTitle, mm8::SessionSaveBoundary::Crash) ? CRASH_AUTOSAVE_WRITTEN : CRASH_AUTOSAVE_FAILED;
    const bool written = !saveGame(true, false, fmt::format("saves/{}", fileName), crashAutosaveStoredTitle).locationName.empty();
    return written ? CRASH_AUTOSAVE_WRITTEN : CRASH_AUTOSAVE_FAILED;
}

CrashAutosaveOutcome writeCrashAutosave() {
    if (!crashAutosaveEnabled.load())
        return CRASH_AUTOSAVE_SKIPPED;
    bool expected = false;
    if (!crashAutosaveInProgress.compare_exchange_strong(expected, true))
        return CRASH_AUTOSAVE_SKIPPED;
    MM_AT_SCOPE_EXIT(crashAutosaveInProgress.store(false));

    try {
        if (!isOnSavableScreen()) {
            MM_INFO("Crash autosave skipped, the game is not on a screen it saves from");
            return CRASH_AUTOSAVE_SKIPPED;
        }
        const std::string fileName = crashAutosaveFileName();
        const CrashAutosaveOutcome outcome = saveCurrentTitle(fileName);
        if (outcome == CRASH_AUTOSAVE_WRITTEN) {
            MM_INFO("Crash autosave written to '{}'", fileName);
        } else {
            MM_WARNING("Crash autosave to '{}' was not written", fileName);
        }
        return outcome;
    } catch (const std::exception &e) {
        MM_WARNING("Crash autosave failed: {}", e.what());
    } catch (...) {
        MM_WARNING("Crash autosave failed");
    }
    return CRASH_AUTOSAVE_FAILED;
}

std::unique_ptr<BoundedCrashAction> makeFatalCrashAutosave() {
    if (!engine || !engine->config->gameplay.FixCrashAutosaveOnAbort.value())
        return nullptr;
    return std::make_unique<BoundedCrashAction>([] { (void) writeCrashAutosave(); }, std::chrono::seconds(5));
}
