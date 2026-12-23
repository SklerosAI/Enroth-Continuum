#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <unordered_map>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Overlays.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"

#include "Core/Time/Time.h"

#include "Utility/Memory/Blob.h"

// Autosave file name. Note that it's not localized, unlike the autosave title displayed in-game.
constexpr std::string_view autosaveFileName = "autosave.mm7";

// Quicksave file name prefix. Full quicksave file names also contain a number, e.g. "quicksave1.mm7".
constexpr std::string_view quickSaveFileNamePrefix = "quicksave";

struct SaveGameHeader {
    std::string name; // Save name, as displayed in the save list in-game.
    std::string locationName; // Name of the map, e.g. "out01.odm".
    Time playingTime; // Game time of the save.
};

struct SaveGame {
    SaveGameHeader header;
    Party party;
    Timer eventTimer;
    ActiveOverlayList overlays;
    std::array<NPCData, 501> npcData;
    std::array<uint16_t, 51> npcGroups;
    std::unordered_map<std::string, Blob> mapDeltas;
    Blob thumbnail;
};

struct SaveGameLite {
    SaveGameHeader header;
    Blob thumbnail;
};

/** Runtime storage for map deltas from the currently loaded save. */
extern std::unordered_map<std::string, Blob> pMapDeltas;

/** Copies parked MM8 deltas and encodes the current map without parking, compaction or live visit-time changes. */
std::unordered_map<std::string, Blob> captureMM8MapDeltas(Time visitTime);

namespace mm8 {
/** Native defeat parks the current map before time passes, except in the Arena. No durable slot is written. */
void parkCurrentMapBeforeDeath();
/** Refresh the source map's RAM delta after its transport leave callbacks, without rewriting the paid autosave. */
void parkCurrentMapAfterTransportLeave(const Party &source, MapId sourceMap, uint64_t sourceGeneration);

/** Refresh a valid cross-map defeat callback's RAM delta without advancing the original pre-week visit timestamp. */
void parkCurrentMapAfterDeathLeave(const Party &source, MapId sourceMap, uint64_t sourceGeneration, Time parkedVisitTime);
} // namespace mm8

// Returns false when a save cannot be safely admitted without changing the live game state.
bool loadGame(std::string_view fileName);

/**
 * Read-only choice of the file `loadGame` loads an MM7 slot of a native profile from.
 *
 * @param profileRoot               Native MM7 profile folder.
 * @param fileName                  Slot file name, e.g. "save000.mm7".
 * @return                          Bytes of the primary, or of the backup when the primary doesn't load. Nothing when
 *                                  the slot has neither file. Throws when neither file loads.
 */
std::optional<mm7::SaveFileCandidate> preflightMM7SaveSlot(const std::filesystem::path &profileRoot, std::string_view fileName);
std::pair<SaveGameHeader, Blob> createSaveData(bool resetWorld, std::string_view title);
SaveGameHeader saveGame(bool isAutoSave, bool resetWorld, std::string_view path, std::string_view title = {});
void autoSave();
/** Resolves the current title's actual Arena, without sharing map ordinals between titles. */
bool isCurrentMapArena();

/**
 * Saves the game.
 *
 * @param fileName                  Name of the file to save into, e.g. "save000.mm7". Pass an empty string to save
 *                                  into the first free `saveNNN.mm7`.
 * @param title                     Save title to display in the save list in-game.
 */
void doSavegame(std::string fileName, std::string_view title);
void saveNewGame();

namespace mm8::testing {
void setLoadGameOverride(std::function<bool(std::string_view)> callback);
bool hasLoadGameOverride();
} // namespace mm8::testing

namespace mm6::testing {
// Dedicated headless integration seam. When set, it replaces the MM6
// new-game session. Never install this for a user session.
void setNewGameSaveOverride(std::function<void()> callback);

// Fresh-process GameTest seam. When present, it replaces the numbered-slot MM6
// load. The callback must stage and validate its disposable slot before
// publication; it must never be installed for a user session.
void setLoadGameOverride(std::function<void(std::string_view)> callback);

// Route only a synthetic main-menu QuickLoad event to the disposable MM6
// autosave. Normal MM6 quickload remains guarded.
void setMainMenuAutosaveQuickLoadOverride(bool enabled);
} // namespace mm6::testing

void quickSaveGame();
void quickLoadGame();

/**
 * @param fileName                  MM7 or MM8 slot file name, e.g. "quicksave0.mm7".
 * @return                          Whether `loadGame` has a file to try for the slot, its primary or a backup it
 *                                  loads from.
 */
bool saveSlotHasFile(std::string_view fileName);
std::string getCurrentQuickSave();
const std::string &quickSaveDisplayName();
