#include "SaveLoad.h"

#include <algorithm>
#include <cassert>
#include <functional>
#include <unordered_map>
#include <string>
#include <string_view>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/Resources/ResourceManager.h"
#include "Engine/Mods/MinotaurCleric.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Localization.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6NewGameSession.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/MM7/MM7SaveValidation.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"

#include "Engine/Objects/SpriteObject.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"

#include "Engine/Spells/CastSpellInfo.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/MM6SaveLoadMenu.h"
#include "GUI/UI/MM8SaveLoadMenu.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Snapshots/SnapshotSerialization.h"
#include "Library/Image/Pcx.h"
#include "Library/Logger/Logger.h"
#include "Library/LodFormats/LodFormats.h"

std::unordered_map<std::string, Blob> pMapDeltas;

namespace {
std::function<void()> mm6NewGameSaveOverride;
std::function<void(std::string_view)> mm6LoadGameOverride;
std::function<bool(std::string_view)> mm8LoadGameOverride;

void reportFailedMM7SaveAction() {
    if (engine->_statusBar)
        engine->_statusBar->setEvent(LSTR_ERROR);
    if (pAudioPlayer)
        pAudioPlayer->playUISound(SOUND_error);
}

std::string firstFreeMm7SavePath() {
    for (int i = 0;; i++) {
        const std::string path = fmt::format("saves/save{:03}.mm7", i);
        if (!ufs->exists(path) && !ufs->exists(path + ".bak"))
            return path;
    }
}

/**
 * @param path                          `saves/` and the slot's file name, or `saves/` alone for a new numbered save.
 * @param bytes                         Encoded save.
 * @return                              True. A refused or failed write throws.
 */
bool writeMm7Save(std::string_view path, const Blob &bytes) {
    const auto profileRoot = mm7::startupNativeProfileRoot();
    constexpr std::string_view savesPrefix = "saves/";
    const bool newSave = path == savesPrefix;
    if (!profileRoot || !path.starts_with(savesPrefix) || !pGames_LOD || !pGames_LOD->isOpen()) {
        ufs->write(newSave ? firstFreeMm7SavePath() : std::string(path), bytes);
        return true;
    }

    const std::string_view slotName = path.substr(savesPrefix.size());
    const auto validate = [](std::span<const std::uint8_t> candidate) {
        return mm7::preflightNativeSaveStructure(candidate, GameTitle::MM7, *pGames_LOD);
    };
    const std::span<const std::uint8_t> candidate(static_cast<const std::uint8_t *>(bytes.data()), bytes.size());
    if (newSave)
        mm7::writeNewAtomicSaveSlot(*profileRoot, candidate, validate);
    else
        mm7::writeAtomicSaveSlot(*profileRoot, slotName, candidate, validate);
    return true;
}
} // namespace

void mm6::testing::setNewGameSaveOverride(std::function<void()> callback) {
    mm6NewGameSaveOverride = std::move(callback);
}

void mm6::testing::setLoadGameOverride(std::function<void(std::string_view)> callback) {
    mm6LoadGameOverride = std::move(callback);
}

void mm8::testing::setLoadGameOverride(std::function<bool(std::string_view)> callback) {
    mm8LoadGameOverride = std::move(callback);
}

bool mm8::testing::hasLoadGameOverride() {
    return static_cast<bool>(mm8LoadGameOverride);
}

static bool isLoadableMM7Save(std::span<const std::uint8_t> bytes) {
    return pGames_LOD && pGames_LOD->isOpen() && mm7::preflightNativeSaveStructure(bytes, GameTitle::MM7, *pGames_LOD);
}

std::optional<mm7::SaveFileCandidate> preflightMM7SaveSlot(const std::filesystem::path &profileRoot, std::string_view fileName) {
    return mm7::preflightSaveSlot(profileRoot, fileName, isLoadableMM7Save);
}

bool loadGame(std::string_view fileName) {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (mm8LoadGameOverride) {
            try {
                return mm8LoadGameOverride(fileName);
            } catch (const std::exception &error) {
                if (engine->_mm8SessionRestore)
                    throw; // The caller quarantines a partially published world.
                MM_WARNING("MM8 detached load refused: {}", error.what());
                return false;
            }
        }
        if (mm8::startupSessionProfile())
            return mm8::loadSession(fileName);
        const std::string refusal = mm8::startupSessionProfileRefusal();
        engine->_statusBar->setEvent(refusal.empty() ? "Loading is unavailable in the MM8 session preview." : refusal);
        return false;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        if (mm6LoadGameOverride) {
            mm6LoadGameOverride(fileName);
        } else {
            mm6::loadFirstMapManualSlot(fileName);
        }
        return true;
    }

    Blob saveBytes;
    try {
        if (const auto profileRoot = mm7::startupNativeProfileRoot()) {
            // Select a valid backup read-only when a native primary is corrupt;
            // recovery is deliberately a separate, explicit user decision.
            const auto candidate = preflightMM7SaveSlot(*profileRoot, fileName);
            if (!candidate) {
                MM_WARNING("loadGame: '{}' doesn't exist", fileName);
                reportFailedMM7SaveAction();
                return false;
            }
            saveBytes = Blob::copy(candidate->bytes.data(), candidate->bytes.size());
        } else {
            const std::string path = fmt::format("saves/{}", fileName);
            if (!ufs->exists(path)) {
                MM_WARNING("loadGame: '{}' doesn't exist", fileName);
                reportFailedMM7SaveAction();
                return false;
            }
            saveBytes = Blob::copy(ufs->read(path));
            if (!isLoadableMM7Save(std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(saveBytes.data()), saveBytes.size()))) {
                MM_WARNING("loadGame: '{}' failed MM7 structural save admission", fileName);
                reportFailedMM7SaveAction();
                return false;
            }
        }
    } catch (const std::exception &e) {
        MM_WARNING("loadGame: '{}' failed MM7 structural save admission: {}", fileName, e.what());
        reportFailedMM7SaveAction();
        return false;
    }

    auto snapshot = std::make_unique<SaveGame_MM7>();
    deserialize(saveBytes, snapshot.get());

    if (!mm7::mods::dragoonClassEnabled(GameTitle::MM7) &&
        std::ranges::any_of(snapshot->party.characters, [](const Character_MM7 &character) {
            return character.classType >= std::to_underlying(CLASS_DRAGOON) &&
                   character.classType <= std::to_underlying(CLASS_DREAD_LANCER);
        })) {
        MM_WARNING("Enable the Dragoon class mod in Atlas to load this save.");
        reportFailedMM7SaveAction();
        if (engine->_statusBar)
            engine->_statusBar->setEvent("Enable Dragoon in Atlas to load this save.");
        return false;
    }

    if (std::ranges::any_of(snapshot->party.characters, [](const Character_MM7 &character) {
            return minotaur::isMM7Class(static_cast<Class>(character.classType)) || character.currentFace >= 25 || character.prevFace >= 25;
        }) && (!minotaur::ready(GameTitle::MM7) || !engine->resources()->hasMinotaurArt())) {
        MM_WARNING("Enable Minotaur Cleric and select MM8 data in Atlas to load this save.");
        reportFailedMM7SaveAction();
        if (engine->_statusBar)
            engine->_statusBar->setEvent("Enable Minotaur Cleric and select MM8 data in Atlas.");
        return false;
    }

    engine->_lastLoadedSaveFileName = fileName;
    CastSpellInfoHelpers::cancelSpellCastInProgress();
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    if (pParty->bTurnBasedModeOn) {
        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false;
    }

    SaveGame state;
    reconstruct(*snapshot, &state);

    // Move loaded state to global variables.
    mm7::mods::cancelMonsterLootNewGameDragon();
    *pParty = std::move(state.party);
    *gameTimer = std::move(state.eventTimer);
    *pActiveOverlayList = std::move(state.overlays);
    pNPCStats->pNPCData.assign(state.npcData.begin(), state.npcData.end());
    pNPCStats->pGroups = std::move(state.npcGroups);
    pMapDeltas = std::move(state.mapDeltas);

    // Patch up the game timer.
    gameTimer->setPaused(true); // We're loading the game now => game timer is paused.
    gameTimer->setTurnBased(false);

    // We always start in realtime after loading a game.
    pParty->bTurnBasedModeOn = false;

    // Vanilla MM7's evil temples and Reanimate could make a Lich a zombie. Only the temples swapped in a zombie face,
    // 23 or 24, and they kept the Lich face in uPrevFace.
    for (Character &character : pParty->pCharacters) {
        if (character.classType == CLASS_LICH && character.IsZombie()) {
            character.conditions.reset(CONDITION_ZOMBIE);
            if (character.uCurrentFace == 23 || character.uCurrentFace == 24) {
                character.uCurrentFace = character.uPrevFace;
                character.uVoiceID = character.uPrevVoiceID;
            }
        }
    }

    pParty->setActiveCharacterIndex(-1);
    pParty->setActiveToFirstCanAct();

/*
    for (int i = 0; i < 4; ++i) {
        if (pParty->pCharacters[i].uQuickSpell) {
            AA1058_PartyQuickSpellSound[i].AddPartySpellSound(
                pParty->pCharacters[i].uQuickSpell, i + 1);
        }

        for (int j = 0; j < 2; ++j) {
            int uEquipIdx = pParty->pCharacters[i].pEquipment[j];
            if (uEquipIdx) {
                int pItemID = pParty->pCharacters[i]
                                  .pInventoryItemList[uEquipIdx - 1]
                                  .uItemID;
                if (pItemTable->pItems[pItemID].uEquipType == ITEM_TYPE_WAND &&
                    pItemID) {
                    assert(false);  // looks like offset in player's inventory
                                     // and wand_lut much like case in 0042ECB5
                    stru_A750F8[i].AddPartySpellSound(
                        wand_spell_ids[pItemID], i + 9);
                }
            }
        }
    }
*/
    current_screen_type = SCREEN_GAME;

    SetUserInterface(pParty->alignment);

    if (!pGames_LOD->exists(state.header.locationName)) {
        MM_ERROR("Unable to find: {}!", state.header.locationName);
    }

    // TODO(captainurist): the start point is a placeholder, the save carries the party's position and the loaders
    //                     skip placement when loading. MapDestination has no way to say that.
    engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo(state.header.locationName), MAP_START_POINT_PARTY);

    engineFlags |= ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE;

    // pAudioPlayer->SetMusicVolume(engine->config->music_level);
    // pAudioPlayer->SetMasterVolume(engine->config->sound_level);

    MM7Initialization();

    // TODO: disable flashing for all books until we save state to savegame file
    bFlashQuestBook = false;
    bFlashAutonotesBook = false;
    bFlashHistoryBook = false;
    return true;
}

namespace {
struct StagedSaveData {
    SaveGameHeader header;
    Blob blob;
    std::unordered_map<std::string, Blob> mapDeltas;
    Time *liveVisitTime = nullptr;
    Time visitTime;

    void commit() noexcept {
        static_assert(std::is_nothrow_copy_assignable_v<SpriteObject>);
        static_assert(std::is_nothrow_destructible_v<SpriteObject>);
        if (liveVisitTime) {
            *liveVisitTime = visitTime;
            CompactLayingItemsList();
        }
        pMapDeltas.swap(mapDeltas);
    }
};

template<class Delta, class Location>
Blob encodeDelta(const Location &location, Time visitTime) {
    Delta delta{};
    if constexpr (std::is_same_v<Delta, IndoorDelta_MM8> || std::is_same_v<Delta, OutdoorDelta_MM8>)
        snapshot(location, &delta, mm8::liveInventoryContext(), mm8::nativeChestSizes());
    else
        snapshot(location, &delta);
    delta.lastVisitTime = visitTime.ticks();
    // MM8 retains pool slots and their opaque spell owners. Renumbering also invalidates packed sprite references.
    if constexpr (!std::is_same_v<Delta, IndoorDelta_MM8> && !std::is_same_v<Delta, OutdoorDelta_MM8>)
        std::erase_if(delta.spriteObjects, [](const SpriteObject_MM7 &sprite) { return !sprite.objectDescId; });
    Blob result;
    serialize(delta, &result);
    return result;
}

/**
 * @param visitTime                     Time to record as the party's last visit to the map.
 * @return                              Name of the current map's delta, e.g. `d29.dlv`, and the delta, compressed.
 */
std::pair<std::string, Blob> encodeCurrentMapDelta(Time visitTime) {
    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    Blob uncompressed;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        uncompressed = mm8 ? encodeDelta<IndoorDelta_MM8>(*pIndoor, visitTime) : encodeDelta<IndoorDelta_MM7>(*pIndoor, visitTime);
    } else {
        assert(uCurrentlyLoadedLevelType == LEVEL_OUTDOOR);
        uncompressed = mm8 ? encodeDelta<OutdoorDelta_MM8>(*pOutdoor, visitTime) : encodeDelta<OutdoorDelta_MM7>(*pOutdoor, visitTime);
    }

    std::string deltaName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    size_t pos = deltaName.find_last_of('.');
    deltaName[pos + 1] = 'd';
    return {std::move(deltaName), lod::encodeCompressed(uncompressed)};
}

void parkCurrentMap() {
    const Time visitTime = pParty->GetPlayingTime();
    auto [deltaName, deltaBlob] = encodeCurrentMapDelta(visitTime);
    pMapDeltas.insert_or_assign(std::move(deltaName), std::move(deltaBlob));
    (uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime) = visitTime;
    if (engine->gameTitle() != GameTitle::MM8)
        CompactLayingItemsList();
}

StagedSaveData stageSaveData(bool resetWorld, std::string_view title) {
    StagedSaveData staged;

    std::string currentMapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;

    // Populate SaveGameState from global variables.
    SaveGame state;
    state.header.name = title;
    state.header.locationName = currentMapName;
    state.header.playingTime = pParty->GetPlayingTime();
    state.party = *pParty;
    state.eventTimer = *gameTimer;
    state.overlays = *pActiveOverlayList;
    if (pNPCStats->pNPCData.size() != state.npcData.size())
        throw std::runtime_error("NPC table size doesn't match the save layout");
    std::ranges::copy(pNPCStats->pNPCData, state.npcData.begin());
    state.npcGroups = pNPCStats->pGroups;

    // Populate map deltas.
    if (resetWorld) {
        // New game - copy ddm & dlv files from games.lod.
        for (const std::string &name : pGames_LOD->ls())
            if (name.ends_with(".ddm") || name.ends_with(".dlv"))
                state.mapDeltas[name] = pGames_LOD->read(name);
    } else {
        // Location change - copy from current save & serialize current location delta.
        // Blob is move-only, so we need explicit copies.
        for (const auto &[key, value] : pMapDeltas)
            state.mapDeltas[key] = Blob::share(value);

        staged.visitTime = pParty->GetPlayingTime();
        staged.liveVisitTime = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? &pIndoor->lastVisitTime : &pOutdoor->lastVisitTime;
        auto [deltaName, deltaBlob] = encodeCurrentMapDelta(staged.visitTime);
        state.mapDeltas[deltaName] = std::move(deltaBlob);
    }

    // Capture thumbnail.
    state.thumbnail = pcx::encode(render->MakeViewportScreenshot(150, 112));

    Blob blob;
    serialize(state, &blob, tags::via<SaveGame_MM7>);

    staged.header = std::move(state.header);
    staged.blob = std::move(blob);
    staged.mapDeltas = std::move(state.mapDeltas);
    return staged;
}
} // namespace

std::unordered_map<std::string, Blob> captureMM8MapDeltas(Time visitTime) {
    if (engine->gameTitle() != GameTitle::MM8 || !pMapTable ||
        engine->_currentLoadedMapId < MAP_FIRST || engine->_currentLoadedMapId > MAP_LAST ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw std::runtime_error("MM8 map capture requires a loaded native map");
    const auto &name = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    if ((!name.ends_with(".blv") && !name.ends_with(".odm")) ||
        (uCurrentlyLoadedLevelType == LEVEL_INDOOR) != name.ends_with(".blv"))
        throw std::runtime_error("MM8 map capture requires matching map metadata and geometry");
    std::unordered_map<std::string, Blob> result;
    for (const auto &[key, bytes] : pMapDeltas)
        result.emplace(key, Blob::share(bytes));
    auto [key, bytes] = encodeCurrentMapDelta(visitTime);
    result.insert_or_assign(std::move(key), std::move(bytes));
    return result;
}

void mm8::parkCurrentMapAfterTransportLeave(const Party &source, MapId sourceMap, uint64_t sourceGeneration) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || pParty != &source || !pMapTable ||
        engine->_currentLoadedMapId != sourceMap || sourceMap < MAP_FIRST || sourceMap > MAP_LAST ||
        mm8SessionBackingGeneration() != sourceGeneration || engine->_pendingTransition ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw std::runtime_error("MM8 post-transport parking requires the unchanged loaded source session");
    parkCurrentMap();
}

void mm8::parkCurrentMapAfterDeathLeave(const Party &source, MapId sourceMap, uint64_t sourceGeneration, Time parkedVisitTime) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || pParty != &source || !pMapTable ||
        engine->_currentLoadedMapId != sourceMap || sourceMap < MAP_FIRST || sourceMap > MAP_LAST ||
        mm8SessionBackingGeneration() != sourceGeneration || engine->_pendingTransition ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw std::runtime_error("MM8 post-defeat parking requires the unchanged loaded source session");
    if (isCurrentMapArena())
        return; // Preserve the native defeat parking exemption.
    auto [name, bytes] = encodeCurrentMapDelta(parkedVisitTime);
    pMapDeltas.insert_or_assign(std::move(name), std::move(bytes));
    (uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime) = parkedVisitTime;
}

void mm8::parkCurrentMapBeforeDeath() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !pParty || !pMapTable ||
        engine->_currentLoadedMapId < MAP_FIRST || engine->_currentLoadedMapId > MAP_LAST ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw std::runtime_error("MM8 defeat parking requires a loaded MM8 world");
    if (!isCurrentMapArena())
        parkCurrentMap();
}

std::pair<SaveGameHeader, Blob> createSaveData(bool resetWorld, std::string_view title) {
    if (engine->gameTitle() == GameTitle::MM8)
        throw std::runtime_error("MM8 session preview cannot encode a save.");
    if (engine->gameTitle() == GameTitle::MM6)
        throw std::runtime_error("MM6 save encoding is unavailable until the EC6 transaction is complete");

    StagedSaveData staged = stageSaveData(resetWorld, title);
    return {std::move(staged.header), std::move(staged.blob)};
}

SaveGameHeader saveGame(bool isAutoSave, bool resetWorld, std::string_view path, std::string_view title) {
    if (engine->gameTitle() == GameTitle::MM8) {
        engine->_statusBar->setEvent("Saving is unavailable in the MM8 session preview.");
        return {};
    }
    if (engine->gameTitle() == GameTitle::MM6)
        throw std::runtime_error("MM6 save writing is unavailable until the EC6 transaction is complete");

    assert(isAutoSave || !title.empty());
    assert(engine->_currentLoadedMapId != MAP_ARENA || isAutoSave); // No manual saves in Arena.

    if (engine->_currentLoadedMapId == MAP_ARENA) {
        return {};
    }

    StagedSaveData staged = stageSaveData(resetWorld, title);

    try {
        writeMm7Save(path, staged.blob);
    } catch (const std::exception &e) {
        MM_WARNING("saveGame: failed to write {}: {}", isAutoSave ? "autosave" : "save", e.what());
        if (isAutoSave) {
            staged.commit(); // Map loads read pMapDeltas, written file or not.
            reportFailedMM7SaveAction();
        }
        return {};
    }

    staged.commit();
    return std::move(staged.header);
}

bool isCurrentMapArena() {
    if (engine->gameTitle() == GameTitle::MM6)
        return engine->_currentLoadedMapId != MAP_INVALID && pMapTable->pInfos[engine->_currentLoadedMapId].fileName == "zarena.blv";
    return engine->gameTitle() == GameTitle::MM8
        ? engine->_currentLoadedMapId == pMapTable->GetMapInfo("d42.blv")
        : engine->_currentLoadedMapId == MAP_ARENA;
}

void autoSave() {
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6AutoSave();
        return;
    }
    if (engine->gameTitle() == GameTitle::MM8) {
        if (isCurrentMapArena()) {
            // MM8 writes no autosave when the party leaves the Arena and says nothing about it (0x45E447).
        } else if (mm8::startupSessionProfile()) {
            mm8::saveSession("autosave.mm8", localization->str(LSTR_AUTOSAVE), mm8::SessionSaveBoundary::BeforeTransition);
        } else if (const std::string refusal = mm8::startupSessionProfileRefusal(); !refusal.empty()) {
            engine->_statusBar->setEvent(refusal);
        }
        parkCurrentMap(); // Travel retains RAM state even if a durable autosave was refused.
        mm8::stageTravelDeparture(); // A destination that fails to load returns the party to this.
        return;
    }
    saveGame(true, false, fmt::format("saves/{}", autosaveFileName), localization->str(LSTR_AUTOSAVE));
}

void doSavegame(std::string fileName, std::string_view title) {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (mm8::startupSessionProfile()) {
            mm8SaveFromMenu(fileName, title);
        } else {
            const std::string refusal = mm8::startupSessionProfileRefusal();
            engine->_statusBar->setEvent(refusal.empty() ? "Saving is unavailable in the MM8 session preview." : refusal);
        }
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6SaveFromMenu(fileName, title);
        return;
    }
    assert(engine->_currentLoadedMapId != MAP_ARENA); // Not Arena.

    if (saveGame(false, false, fmt::format("saves/{}", fileName), title).locationName.empty()) { // An empty name is a new save.
        reportFailedMM7SaveAction();
        return;
    }

    GUI_UpdateWindows();
    pGUIWindow_CurrentMenu = nullptr;
    current_screen_type = SCREEN_GAME;

    gameTimer->setPaused(false);
    engine->_statusBar->setEvent(LSTR_GAME_SAVED);
}

void saveNewGame() {
    if (engine->gameTitle() == GameTitle::MM8) {
        // Start from native deltas. The initial durable save waits until the first world is prepared.
        std::unordered_map<std::string, Blob> nativeDeltas;
        for (const std::string &name : pGames_LOD->ls())
            if (name.ends_with(".ddm") || name.ends_with(".dlv"))
                nativeDeltas.emplace(name, pGames_LOD->read(name));
        pMapDeltas = std::move(nativeDeltas);
        engine->_currentLoadedMapId = pMapTable->GetMapInfo("out01.odm");
        engine->_mm8SaveMenuSelections = {};
        engine->_lastLoadedSaveFileName.clear();
        return;
    }
    mm7::mods::cancelMonsterLootNewGameDragon();
    if (engine->gameTitle() == GameTitle::MM6 && !mm6NewGameSaveOverride) {
        engine->_lastLoadedSaveFileName.clear();
        mm6::startNewGameSession();
        return;
    }

    if (engine->gameTitle() == GameTitle::MM6) {
        const MapId priorMap = engine->_currentLoadedMapId;
        const auto priorPosition = pParty->pos;
        const auto priorFallStartZ = pParty->uFallStartZ;
        const auto priorPitch = pParty->_viewPitch;
        const auto priorYaw = pParty->_viewYaw;
        std::string priorSaveName = engine->_lastLoadedSaveFileName;
        try {
            engine->_currentLoadedMapId = pMapTable->GetMapInfo("oute3.odm");
            // New Sorpigal's arrival point in the original MM6 coordinate system.
            pParty->pos.x = -10178;
            pParty->pos.y = -11206;
            pParty->pos.z = 340;
            pParty->uFallStartZ = 340;
            pParty->_viewPitch = 0;
            pParty->_viewYaw = 128;
            engine->_lastLoadedSaveFileName.clear();
            mm6NewGameSaveOverride();
        } catch (...) {
            engine->_currentLoadedMapId = priorMap;
            pParty->pos = priorPosition;
            pParty->uFallStartZ = priorFallStartZ;
            pParty->_viewPitch = priorPitch;
            pParty->_viewYaw = priorYaw;
            engine->_lastLoadedSaveFileName.swap(priorSaveName);
            throw;
        }
        return;
    }

    engine->_currentLoadedMapId = MAP_EMERALD_ISLAND;
    pParty->pos.x = 12552;
    pParty->pos.y = 800;
    pParty->pos.z = 193;
    pParty->uFallStartZ = 193;
    pParty->_viewPitch = 0;
    pParty->_viewYaw = 512;
    engine->_lastLoadedSaveFileName.clear(); // Otherwise the save menu would pre-select a save from a previous playthrough.
    saveGame(true, true, fmt::format("saves/{}", autosaveFileName), localization->str(LSTR_AUTOSAVE));
    mm7::mods::armMonsterLootNewGameDragon(engine->gameTitle());
}

void quickSaveGame() {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (!mm8::startupSessionProfile()) {
            const std::string refusal = mm8::startupSessionProfileRefusal();
            engine->_statusBar->setEvent(refusal.empty() ? "Saving is unavailable in the MM8 session preview." : refusal);
            return;
        }
        auto &index = engine->config->gameplay.QuickSavesCount;
        const int previous = index.value();
        index.cycleIncrement();
        const std::string &label = quickSaveDisplayName();
        const std::string &title = label.size() <= 19 && !label.contains('\0') ? label : localization->str(LSTR_QUICKSAVE);
        if (!mm8::saveSession(getCurrentQuickSave(), title, mm8::SessionSaveBoundary::QuickInput)) {
            index.setValue(previous);
            return;
        }
        engine->_statusBar->setEvent(LSTR_GAME_SAVED);
        pAudioPlayer->playUISound(SOUND_StartMainChoice02);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6QuickSave();
        return;
    }
    assert(engine->_currentLoadedMapId != MAP_ARENA); // Not Arena.

    auto &quickSaveIndex = engine->config->gameplay.QuickSavesCount;
    const int previousIndex = quickSaveIndex.value();
    quickSaveIndex.cycleIncrement();
    try {
        if (saveGame(false, false, fmt::format("saves/{}", getCurrentQuickSave()),
                     localization->str(LSTR_QUICKSAVE)).locationName.empty()) {
            quickSaveIndex.setValue(previousIndex);
            reportFailedMM7SaveAction();
            return;
        }
    } catch (...) {
        quickSaveIndex.setValue(previousIndex);
        throw;
    }
    engine->_statusBar->setEvent(LSTR_GAME_SAVED);
    pAudioPlayer->playUISound(SOUND_StartMainChoice02);
}

void quickLoadGame() {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (loadGame(getCurrentQuickSave())) {
            uGameState = GAME_STATE_LOADING_GAME;
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
        }
        return;
    }
    std::string fileName = getCurrentQuickSave();
    if (engine->gameTitle() == GameTitle::MM6) {
        if (!mm6LoadOverGame(fileName))
            return;
        uGameState = GAME_STATE_LOADING_GAME;
        pAudioPlayer->playUISound(SOUND_StartMainChoice02);
        return;
    }

    if (!saveSlotHasFile(fileName)) {
        MM_ERROR("QuickLoadGame:: No quick save could be found!");
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    if (!loadGame(fileName))
        return;
    uGameState = GAME_STATE_LOADING_GAME;
    pAudioPlayer->playUISound(SOUND_StartMainChoice02);
}

bool saveSlotHasFile(std::string_view fileName) {
    const std::string path = fmt::format("saves/{}", fileName);
    const bool backups = engine->gameTitle() == GameTitle::MM8 ||
                         (engine->gameTitle() == GameTitle::MM7 && mm7::startupNativeProfileRoot());
    return ufs->exists(path) || (backups && ufs->exists(path + ".bak"));
}

std::string getCurrentQuickSave() {
    const std::string_view extension = engine->gameTitle() == GameTitle::MM6 ? "ec6" : engine->gameTitle() == GameTitle::MM8 ? "mm8" : "mm7";
    return fmt::format("{}{}.{}", quickSaveFileNamePrefix,
                       engine->config->gameplay.QuickSavesCount.value(), extension);
}

const std::string &quickSaveDisplayName() {
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8LocalizedQuicksaveName.value() &&
        !localization->str(LSTR_MM8_QUICKSAVE).empty())
        return localization->str(LSTR_MM8_QUICKSAVE);
    return localization->str(LSTR_QUICKSAVE);
}
