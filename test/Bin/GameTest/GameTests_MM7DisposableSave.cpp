#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MapEnums.h"
#include "Engine/MM7/MM7SaveValidation.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/FileSystem/Proxy/ProxyFileSystem.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/String/Format.h"

namespace {
constexpr std::string_view slot = "saves/save000.mm7";
constexpr std::string_view fileName = "save000.mm7";
constexpr std::string_view autosavePath = "saves/autosave.mm7";
constexpr int savedGold = 12345;

class FailingSaveWriteFileSystem final : public ProxyFileSystem {
 public:
    using ProxyFileSystem::ProxyFileSystem;

 private:
    void _write(FileSystemPathView path, const Blob &data) override {
        if (path.string().starts_with("saves/"))
            throw std::runtime_error("injected MM7 save write failure");
        ProxyFileSystem::_write(path, data);
    }
};

class ScopedFailingSaveWrite {
 public:
    ScopedFailingSaveWrite() : _original(ufs), _failing(_original) {
        ufs = &_failing;
    }

    ~ScopedFailingSaveWrite() {
        ufs = _original;
    }

    ScopedFailingSaveWrite(const ScopedFailingSaveWrite &) = delete;
    ScopedFailingSaveWrite &operator=(const ScopedFailingSaveWrite &) = delete;

 private:
    FileSystem *_original;
    FailingSaveWriteFileSystem _failing;
};

int groundSwordCount() {
    return static_cast<int>(std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
        return sprite.uObjectDescID != 0 && sprite.containing_item.itemId == ITEM_CRUDE_LONGSWORD;
    }));
}

void dropSword(EngineController &game) {
    pParty->setHoldingItem(Item(ITEM_CRUDE_LONGSWORD));
    game.pressAndReleaseButton(BUTTON_LEFT, 240, 170); // A click in the viewport drops the held item.
    game.tick();
}

std::string prepareOutdoorCaptureProbe() {
    pOutdoor->lastVisitTime = Time::fromTicks(pParty->GetPlayingTime().ticks() - 1);
    pSpriteObjects.emplace_back(); // A free slot that save compaction would remove.
    std::string deltaName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    deltaName[deltaName.size() - 3] = 'd';
    pMapDeltas[deltaName] = Blob::fromString("prior delta sentinel");
    return deltaName;
}

class ScopedLegacyOutdoorDelta {
 public:
    ScopedLegacyOutdoorDelta() : _oldVisit(pOutdoor->lastVisitTime) {
        std::vector<SpriteObject> compacted = pSpriteObjects;
        _originalSprites.swap(pSpriteObjects);
        pSpriteObjects.swap(compacted);
        pOutdoor->lastVisitTime = pParty->GetPlayingTime();
        CompactLayingItemsList();
    }

    ~ScopedLegacyOutdoorDelta() {
        pSpriteObjects.swap(_originalSprites);
        pOutdoor->lastVisitTime = _oldVisit;
    }

    ScopedLegacyOutdoorDelta(const ScopedLegacyOutdoorDelta &) = delete;
    ScopedLegacyOutdoorDelta &operator=(const ScopedLegacyOutdoorDelta &) = delete;

 private:
    Time _oldVisit;
    std::vector<SpriteObject> _originalSprites;
};

bool admitsNativeSave(const Blob &bytes) {
    return mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(bytes.data()), bytes.size()), GameTitle::MM7, *pGames_LOD);
}

void loadSaveFromMainMenu(EngineController &game) {
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::find_if(slots.begin(), slots.end(), [](const SavegameSlot &entry) {
        return entry.fileName == fileName;
    });
    ASSERT_NE(found, slots.end());
    const int index = static_cast<int>(found - slots.begin());
    ASSERT_LT(index, 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", index));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, fileName);
}

void loadCopiedOwnedSlot(EngineController &game, bool useBackup) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    const auto nativeRoot = mm7::startupNativeProfileRoot();
    ASSERT_TRUE(nativeRoot);
    ASSERT_EQ(*nativeRoot, std::filesystem::canonical(std::filesystem::path(ufs->displayPath(""))));
    ASSERT_EQ(window->nativeHandle(), nullptr);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_TRUE(ufs->exists(slot));
    const Blob primary = Blob::copy(ufs->read(slot));
    const std::string_view backupPath = "saves/save000.mm7.bak";
    Blob backup;
    if (useBackup) {
        ASSERT_TRUE(ufs->exists(backupPath));
        backup = Blob::copy(ufs->read(backupPath));
        ASSERT_LT(primary.size(), 1024u);
    } else {
        ASSERT_FALSE(ufs->exists(backupPath));
    }
    const Blob &candidate = useBackup ? backup : primary;
    ASSERT_GT(candidate.size(), 1024u);
    ASSERT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(candidate.data()), candidate.size()),
        GameTitle::MM7, *pGames_LOD));

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::find_if(slots.begin(), slots.end(), [](const SavegameSlot &entry) {
        return entry.fileName == fileName;
    });
    ASSERT_NE(found, slots.end());
    const int index = static_cast<int>(found - slots.begin());
    ASSERT_LT(index, 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", index));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, fileName);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_NE(engine->_currentLoadedMapId, MAP_INVALID);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, fileName);
    EXPECT_TRUE(ufs->read(slot).str() == primary.str());
    if (useBackup)
        EXPECT_TRUE(ufs->read(backupPath).str() == backup.str());
}
} // namespace

GAME_TEST(MM7SaveCapture, FailedWriteLeavesLiveStateUntouched) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    const std::string deltaName = prepareOutdoorCaptureProbe();
    const Time oldVisit = pOutdoor->lastVisitTime;
    const size_t oldSpriteCount = pSpriteObjects.size();

    game.runGameRoutine([] {
        ScopedFailingSaveWrite failingWrite;
        EXPECT_TRUE(saveGame(false, false, "saves/capture-failure.mm7", "Failed capture").locationName.empty());
    });

    EXPECT_EQ(pOutdoor->lastVisitTime, oldVisit);
    EXPECT_EQ(pSpriteObjects.size(), oldSpriteCount);
    ASSERT_FALSE(pSpriteObjects.empty());
    EXPECT_EQ(pSpriteObjects.back().uObjectDescID, 0);
    const bool cacheUnchanged = pMapDeltas.at(deltaName).str() == "prior delta sentinel";
    EXPECT_TRUE(cacheUnchanged);
    EXPECT_FALSE(ufs->exists("saves/capture-failure.mm7"));
}

GAME_TEST(MM7SaveCapture, SuccessfulWriteCommitsStagedStateAndSameBytes) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    const std::string deltaName = prepareOutdoorCaptureProbe();
    const Time oldVisit = pOutdoor->lastVisitTime;
    const size_t oldSpriteCount = pSpriteObjects.size();
    const size_t liveSpriteCount = std::count_if(pSpriteObjects.begin(), pSpriteObjects.end(),
                                                [](const SpriteObject &sprite) { return sprite.uObjectDescID != 0; });
    ASSERT_FALSE(pSpriteObjects.empty());
    const SpriteObject *firstSprite = &pSpriteObjects.front();
    Blob legacyDelta;
    Blob captured;
    SaveGameHeader header;
    game.runGameRoutine([&] {
        {
            ScopedLegacyOutdoorDelta legacy;
            serialize(*pOutdoor, &legacyDelta, tags::via<OutdoorDelta_MM7>);
        }
        captured = createSaveData(false, "Committed capture").second;
        EXPECT_EQ(pOutdoor->lastVisitTime, oldVisit);
        EXPECT_EQ(pSpriteObjects.size(), oldSpriteCount);
        const bool cacheUnchanged = pMapDeltas.at(deltaName).str() == "prior delta sentinel";
        EXPECT_TRUE(cacheUnchanged);
        header = saveGame(false, false, "saves/capture-success.mm7", "Committed capture");
    });
    ASSERT_FALSE(header.locationName.empty());
    ASSERT_TRUE(ufs->exists("saves/capture-success.mm7"));
    const Blob saved = ufs->read("saves/capture-success.mm7");
    EXPECT_TRUE(saved.str() == captured.str());
    EXPECT_EQ(pOutdoor->lastVisitTime, pParty->GetPlayingTime());
    EXPECT_EQ(pSpriteObjects.size(), liveSpriteCount);
    EXPECT_EQ(&pSpriteObjects.front(), firstSprite);

    auto decoded = std::make_unique<SaveGame_MM7>();
    deserialize(saved, decoded.get());
    auto mapBase = std::make_unique<OutdoorLocation_MM7>();
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read(header.locationName)), mapBase.get());
    auto activeDelta = std::make_unique<OutdoorDelta_MM7>();
    const Blob activeDeltaBytes = lod::decodeMaybeCompressed(decoded->mapDeltas.at(deltaName));
    std::string currentBytes(activeDeltaBytes.str());
    std::string legacyBytes(legacyDelta.str());
    ASSERT_GE(currentBytes.size(), sizeof(LocationHeader_MM7));
    ASSERT_GE(legacyBytes.size(), sizeof(LocationHeader_MM7));
    // The old tags::via path leaves field_1C, field_20 and field_24 (offsets 28-39) uninitialized.
    constexpr size_t reservedStart = offsetof(LocationHeader_MM7, field_1C);
    for (size_t i = reservedStart; i < sizeof(LocationHeader_MM7); ++i) {
        currentBytes[i] = 0;
        legacyBytes[i] = 0;
    }
    if (currentBytes != legacyBytes) {
        const auto [current, legacy] = std::mismatch(currentBytes.begin(), currentBytes.end(),
                                                     legacyBytes.begin(), legacyBytes.end());
        ADD_FAILURE() << "active delta differs at offset " << (current - currentBytes.begin())
                      << ", current size " << currentBytes.size() << ", legacy size " << legacyBytes.size();
    }
    deserialize(activeDeltaBytes, activeDelta.get(), tags::context(*mapBase));
    EXPECT_EQ(activeDelta->lastVisitTime, pParty->GetPlayingTime().ticks());
    EXPECT_EQ(activeDelta->spriteObjects.size(), liveSpriteCount);
    EXPECT_TRUE(pMapDeltas.at(deltaName).str() == decoded->mapDeltas.at(deltaName).str());
}

GAME_TEST(MM7SaveFailure, ManualWriteFailureKeepsSaveMenu) {
    game.startNewGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    const bool wasPaused = gameTimer->isPaused();

    game.runGameRoutine([] {
        ScopedFailingSaveWrite failingWrite;
        EXPECT_NO_THROW(doSavegame("save000.mm7", "Failed save"));
    });

    EXPECT_EQ(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(gameTimer->isPaused(), wasPaused);
    EXPECT_EQ(engine->_statusBar->get(), localization->str(LSTR_ERROR));
    EXPECT_FALSE(ufs->exists(slot));
}

GAME_TEST(MM7SaveFailure, QuickWriteFailureKeepsSlotAndReportsError) {
    game.startNewGame();
    const int previousSlot = engine->config->gameplay.QuickSavesCount.value();

    game.runGameRoutine([] {
        ScopedFailingSaveWrite failingWrite;
        EXPECT_NO_THROW(quickSaveGame());
    });

    EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), previousSlot);
    EXPECT_EQ(engine->_statusBar->get(), localization->str(LSTR_ERROR));
    for (int i = 0; i < 5; ++i)
        EXPECT_FALSE(ufs->exists(fmt::format("saves/quicksave{}.mm7", i)));
}

GAME_TEST(MM7SaveFailure, FailedAutosaveKeepsLeftMap) {
    // A failed autosave on a map change lost the map the party left, silently. A sword dropped in Harmondale was gone
    // when the party came back.
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    auto groundSwordsTape = tapes.custom([] { return groundSwordCount(); });
    game.startNewGame();
    game.teleportTo(MAP_HARMONDALE, Vec3f(0, 22200, 2384), 90); // Next to the north edge, facing it.
    test.startTaping();
    dropSword(game);
    {
        ScopedFailingSaveWrite failingWrite;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(10); // The party walks off the edge and the travel window opens.
        game.releaseKey(PlatformKey::KEY_UP);
        game.pressGuiButton("Transition_Yes");
        game.tick();
        game.skipLoadingScreen();
    }
    game.teleportTo(MAP_HARMONDALE, Vec3f(0, 22200, 2384), 90);

    EXPECT_EQ(mapTape, tape(MAP_HARMONDALE, MAP_TULAREAN_FOREST, MAP_HARMONDALE));
    EXPECT_EQ(groundSwordsTape, tape(1, 0, 1));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_ERROR));
}

GAME_TEST(MM7SaveFailure, FailedNewGameAutosaveStartsFreshWorld) {
    // A New Game whose autosave failed to write went on in the previous game's world. A sword the previous party
    // dropped in Harmondale still lay there.
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    auto groundSwordsTape = tapes.custom([] { return groundSwordCount(); });
    game.startNewGame();
    game.teleportTo(MAP_HARMONDALE, Vec3f(0, 22200, 2384), 90); // Next to the north edge, facing it.
    test.startTaping();
    dropSword(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave. The session now holds Harmondale with the sword.
    game.tick();
    {
        ScopedFailingSaveWrite failingWrite;
        game.startNewGame();
    }
    game.teleportTo(MAP_HARMONDALE, Vec3f(0, 22200, 2384), 90);

    EXPECT_EQ(mapTape, tape(MAP_HARMONDALE, MAP_EMERALD_ISLAND, MAP_HARMONDALE));
    EXPECT_EQ(groundSwordsTape.frontBack(), tape(1, 0));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_ERROR));
}

GAME_TEST(MM7LoadAdmission, CorruptBodyRefusesBeforeLiveStateChanges) {
    constexpr std::string_view corruptPath = "saves/corrupt-body.mm7";
    constexpr std::string_view corruptName = "corrupt-body.mm7";

    game.startNewGame();
    const int originalGold = pParty->uNumGold;
    const std::string originalLastLoaded = engine->_lastLoadedSaveFileName;

    auto corrupt = std::make_unique<SaveGame_MM7>();
    deserialize(game.saveGame(), corrupt.get());
    corrupt->party.characters[0].quickSpell = 100; // A valid header with a body that would use an invalid spell ID.
    Blob corruptBytes;
    serialize(*corrupt, &corruptBytes);
    ufs->write(corruptPath, corruptBytes);

    EXPECT_FALSE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(corruptBytes.data()), corruptBytes.size()),
        GameTitle::MM7, *pGames_LOD));

    bool admitted = true;
    game.runGameRoutine([&] {
        admitted = loadGame(corruptName);
    });

    EXPECT_FALSE(admitted);
    EXPECT_EQ(pParty->uNumGold, originalGold);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, originalLastLoaded);
    EXPECT_EQ(engine->_statusBar->get(), localization->str(LSTR_ERROR));
}

// These two tests require --mm7-disposable-profile and exact filters. The
// profile is a marked owner-only temp directory, persisted between processes.
GAME_TEST(MM7DisposableSave, DISABLED_WriteFreshProfile) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    const auto nativeRoot = mm7::startupNativeProfileRoot();
    ASSERT_TRUE(nativeRoot);
    EXPECT_EQ(*nativeRoot, std::filesystem::canonical(std::filesystem::path(ufs->displayPath(""))));
    ASSERT_EQ(window->nativeHandle(), nullptr);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(ufs->exists(slot));

    game.startNewGame();
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_EMERALD_ISLAND);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.runGameRoutine([] {
        pParty->uNumGold = savedGold;
        saveGame(false, false, slot, "Disposable MM7 save gate");
        pParty->uNumGold = savedGold + 1;
        saveGame(false, false, slot, "Disposable MM7 resave gate");
    });

    ASSERT_TRUE(ufs->exists(slot));
    ASSERT_TRUE(ufs->exists("saves/save000.mm7.bak"));
    const Blob saved = ufs->read(slot);
    const Blob backup = ufs->read("saves/save000.mm7.bak");
    EXPECT_GT(saved.size(), 1024u);
    EXPECT_GT(backup.size(), 1024u);
    EXPECT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(saved.data()), saved.size()),
        GameTitle::MM7, *pGames_LOD));

    auto badThumbnail = std::make_unique<SaveGame_MM7>();
    deserialize(saved, badThumbnail.get());
    badThumbnail->thumbnail = Blob::fromString("invalid PCX thumbnail");
    Blob thumbnailCandidate;
    serialize(*badThumbnail, &thumbnailCandidate);
    EXPECT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(thumbnailCandidate.data()),
                                      thumbnailCandidate.size()),
        GameTitle::MM7, *pGames_LOD));

    auto inactiveBeacon = std::make_unique<SaveGame_MM7>();
    deserialize(saved, inactiveBeacon.get());
    ASSERT_EQ(inactiveBeacon->party.characters[0].installedBeacons[0].beaconTime, 0);
    inactiveBeacon->lloydImages[{0, 0}] = Blob::fromString("invalid inactive beacon PCX");
    Blob beaconCandidate;
    serialize(*inactiveBeacon, &beaconCandidate);
    EXPECT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(beaconCandidate.data()),
                                      beaconCandidate.size()),
        GameTitle::MM7, *pGames_LOD));
    EXPECT_EQ(pParty->uNumGold, savedGold + 1);

    auto backupState = std::make_unique<SaveGame_MM7>();
    deserialize(backup, backupState.get());
    EXPECT_EQ(backupState->party.numGold, savedGold);

    // Leave the next process with the exact recovery case: the atomic backup
    // is valid, while the primary cannot pass structural admission.
    ufs->write(slot, Blob::fromString("corrupt primary after atomic backup"));
    EXPECT_FALSE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(ufs->read(slot).data()), ufs->read(slot).size()),
        GameTitle::MM7, *pGames_LOD));
}

GAME_TEST(MM7DisposableSave, DISABLED_ReloadFreshProcess) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    const auto nativeRoot = mm7::startupNativeProfileRoot();
    ASSERT_TRUE(nativeRoot);
    EXPECT_EQ(*nativeRoot, std::filesystem::canonical(std::filesystem::path(ufs->displayPath(""))));
    ASSERT_EQ(window->nativeHandle(), nullptr);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_TRUE(ufs->exists(slot));
    const Blob corruptPrimary = ufs->read(slot);
    ASSERT_LT(corruptPrimary.size(), 1024u);
    ASSERT_TRUE(ufs->exists("saves/save000.mm7.bak"));

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::find_if(slots.begin(), slots.end(), [](const SavegameSlot &entry) {
        return entry.fileName == fileName;
    });
    ASSERT_NE(found, slots.end());
    const int index = static_cast<int>(found - slots.begin());
    ASSERT_LT(index, 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", index));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, fileName);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick(2);

    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_currentLoadedMapId, MAP_EMERALD_ISLAND);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, fileName);
    EXPECT_EQ(pParty->uNumGold, savedGold);
    EXPECT_TRUE(ufs->read(slot).str() == corruptPrimary.str());
}

GAME_TEST(MM7DisposableSave, DISABLED_WriteUnreadableAutosave) {
    // Leaves the next process a manual save beside an autosave that was cut short.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_TRUE(mm7::startupNativeProfileRoot());
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    game.startNewGame();
    game.runGameRoutine([] {
        saveGame(false, false, slot, "Unreadable autosave gate");
    });
    ASSERT_TRUE(admitsNativeSave(ufs->read(slot)));
    ASSERT_TRUE(ufs->exists(autosavePath));
    ufs->write(autosavePath, Blob::fromString("autosave cut short"));
}

GAME_TEST(MM7DisposableSave, DISABLED_AutosaveOverUnreadableFile) {
    // One unreadable autosave.mm7 refused every later autosave, so no map change was autosaved again.
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_TRUE(mm7::startupNativeProfileRoot());
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const Blob unreadable = Blob::copy(ufs->read(autosavePath));
    ASSERT_FALSE(admitsNativeSave(unreadable));
    ASSERT_NO_FATAL_FAILURE(loadSaveFromMainMenu(game));
    game.teleportTo(MAP_HARMONDALE, Vec3f(0, 22200, 2384), 90); // Next to the north edge, facing it.
    test.startTaping();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(10); // The party walks off the edge and the travel window opens.
    game.releaseKey(PlatformKey::KEY_UP);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();

    EXPECT_EQ(mapTape, tape(MAP_HARMONDALE, MAP_TULAREAN_FOREST));
    EXPECT_MISSES(statusTape, localization->str(LSTR_ERROR));
    const Blob autosave = ufs->read(autosavePath);
    ASSERT_TRUE(admitsNativeSave(autosave));
    SaveGameLite header;
    deserialize(autosave, &header, tags::via<SaveGameLite_MM7>);
    EXPECT_EQ(header.header.locationName, pMapTable->pInfos[MAP_HARMONDALE].fileName);
    EXPECT_TRUE(ufs->read("quarantined-saves/save-0000/autosave.mm7").str() == unreadable.str());
    EXPECT_FALSE(ufs->exists("saves/autosave.mm7.bak"));
}

// The runner stages copies of an owner save in a marked temporary profile.
// These probes never open the original file from inside the game process.
GAME_TEST(MM7OwnedSaveProbe, DISABLED_LoadCopiedPrimary) {
    loadCopiedOwnedSlot(game, false);
}

GAME_TEST(MM7OwnedSaveProbe, DISABLED_LoadCopiedBackup) {
    loadCopiedOwnedSlot(game, true);
}

GAME_TEST(MM7SaveCapture, LegacySnapshotKeepsNoteAndRecoveryWidths) {
    game.startNewGame();
    pParty->_autonoteBits.reset();
    pParty->setAutonote(1);
    pParty->setAutonote(208);
    for (size_t i = 0; i < pParty->pTurnBasedCharacterRecoveryTimes.size(); i++)
        pParty->pTurnBasedCharacterRecoveryTimes[i] = Duration::fromTicks(123 + i);

    auto wire = std::make_unique<Party_MM7>();
    snapshot(*pParty, wire.get());
    ASSERT_EQ(wire->autonoteBits.size(), 26);
    EXPECT_EQ(wire->autonoteBits.front(), 0x80);
    EXPECT_EQ(wire->autonoteBits.back(), 0x01);
    ASSERT_EQ(wire->turnBasedPlayerRecoveryTimes.size(), 4);
    for (size_t i = 0; i < wire->turnBasedPlayerRecoveryTimes.size(); i++)
        EXPECT_EQ(wire->turnBasedPlayerRecoveryTimes[i], 123 + i);

    auto restored = std::make_unique<Party>(*pParty);
    restored->pTurnBasedCharacterRecoveryTimes.fill(999_ticks);
    restored->pCharacters[0].mm8Biography = "Synthetic title-owned identity";
    restored->pCharacters[0].mm8RosterReceiptBit = 449;
    restored->pCharacters[0].mm8SpellbookPage = 11;
    reconstruct(*wire, restored.get());
    EXPECT_TRUE(restored->hasAutonote(1));
    EXPECT_TRUE(restored->hasAutonote(208));
    for (size_t i = 0; i < wire->turnBasedPlayerRecoveryTimes.size(); i++)
        EXPECT_EQ(restored->pTurnBasedCharacterRecoveryTimes[i], Duration::fromTicks(123 + i));
    EXPECT_EQ(restored->pTurnBasedCharacterRecoveryTimes.back(), 0_ticks);
    EXPECT_TRUE(restored->pCharacters[0].mm8Biography.empty());
    EXPECT_EQ(restored->pCharacters[0].mm8RosterReceiptBit, 0);
    EXPECT_EQ(restored->pCharacters[0].mm8SpellbookPage, 0);
}
