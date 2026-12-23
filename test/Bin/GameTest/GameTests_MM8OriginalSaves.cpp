#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionClock.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SessionRng.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Random/MersenneTwisterRandomEngine.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

struct OriginalSaveState {
    std::string map;
    std::vector<std::string> names;
    std::vector<int> levels;
    int64_t gold = 0;
    int64_t food = 0;

    bool operator==(const OriginalSaveState &) const = default;
};

struct ImportedCharacterProgress {
    Class characterClass = {};
    uint64_t experience = 0;
    int skillPoints = 0;
    int health = 0;
    int mana = 0;
    std::array<ItemId, MM8CharacterRecord::nativeItemCount> items = {};
    std::array<ItemId, MM8CharacterRecord::equipmentLinkCount> worn = {};

    bool operator==(const ImportedCharacterProgress &) const = default;
};

struct ImportedMM8Progress {
    std::vector<ImportedCharacterProgress> roster;
    IndexedBitset<1, 512> quests;
    IndexedBitset<1, 300> autonotes;
    Vec3f position;
    int64_t calendar = 0;
    int64_t simulationTime = 0;
    bool paused = false;
    bool turnBased = false;
    GameplayRandomState rng;
    decltype(OutdoorDelta_MM8::fullyRevealedCells) explored;
    decltype(OutdoorDelta_MM8::partiallyRevealedCells) glimpsed;
    decltype(PersistentVariables_MM7::mapVars) mapVariables;
    int64_t lastVisit = 0;
};

static ImportedMM8Progress readMM8Progress(const MM8SaveEnvelope &packet, const std::string &map, const GameplayRandomState &rng) {
    ImportedMM8Progress result;
    const MM8PartyRecord party(packet.read("party.bin"));
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        const auto body = party.character(index);
        ImportedCharacterProgress progress{body.classType(), static_cast<uint64_t>(body.experience()),
            static_cast<int>(body.skillPoints()), body.health(), body.mana()};
        for (int item = 0; item < MM8CharacterRecord::nativeItemCount; ++item)
            progress.items[item] = static_cast<ItemId>(body.rawItem(item).rawDword(MM8ItemDword::NUMBER));
        for (int slot = 0; slot < MM8CharacterRecord::equipmentLinkCount; ++slot) {
            const int link = body.rawEquipmentLink(slot);
            if (link)
                progress.worn[slot] = progress.items.at(link - 1);
        }
        result.roster.push_back(std::move(progress));
    }
    const auto globals = readMM8PartyGlobals(party);
    result.quests = globals.questBits;
    result.autonotes = globals.autonoteBits;
    result.position = Vec3f(globals.position[0], globals.position[1], globals.position[2]);
    result.calendar = globals.playingTimeTicks;
    MM8SessionClock clock;
    deserialize(packet.read("clock.bin"), &clock);
    result.simulationTime = clock.totalElapsedTicks;
    result.paused = true;
    result.rng = rng;

    const auto &games = engine->_mm8SessionResources->view().originalGames;
    auto base = std::make_unique<OutdoorLocation_MM8>();
    decodeMM8OutdoorBase(games.read(map), base.get());
    OutdoorDelta_MM8 delta;
    decodeMM8OutdoorDelta(packet.read(map.substr(0, map.size() - 3) + "ddm"), *base, &delta);
    result.explored = delta.fullyRevealedCells;
    result.glimpsed = delta.partiallyRevealedCells;
    result.mapVariables = delta.eventVariables.mapVars;
    result.lastVisit = delta.lastVisitTime;
    return result;
}

static ImportedMM8Progress liveMM8Progress() {
    ImportedMM8Progress result;
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        const auto &body = pParty->pCharacters.rosterAt(index);
        ImportedCharacterProgress progress{body.classType, body.experience, body.uSkillPoints, body.GetHealth(), body.GetMana()};
        for (const auto entry : body.inventory.entries())
            progress.items.at(entry.index()) = entry->itemId;
        for (const auto entry : body.inventory.equipment())
            progress.worn.at(static_cast<int>(entry.slot()) - 1) = entry->itemId;
        result.roster.push_back(std::move(progress));
    }
    for (auto id : result.quests.indices())
        result.quests.set(id, pParty->_questBits[static_cast<QuestBit>(id)]);
    result.autonotes = pParty->mm8AutonoteBits;
    result.position = pParty->pos;
    result.calendar = pParty->GetPlayingTime().ticks();
    result.simulationTime = gameTimer->time().ticks();
    result.paused = gameTimer->isPaused();
    result.turnBased = gameTimer->isTurnBased();
    result.rng = application->component<EngineRandomComponent>()->captureGameplayState();
    result.explored = pOutdoor->uFullyRevealedCellOnMap;
    result.glimpsed = pOutdoor->uPartiallyRevealedCellOnMap;
    result.mapVariables = engine->_persistentVariables.mapVars;
    result.lastVisit = pOutdoor->lastVisitTime.ticks();
    return result;
}

static void expectMM8Progress(const ImportedMM8Progress &actual, const ImportedMM8Progress &expected) {
    EXPECT_TRUE(actual.roster == expected.roster) << "Native character progression or equipment changed";
    EXPECT_TRUE(actual.quests == expected.quests) << "Quest book state changed";
    EXPECT_TRUE(actual.autonotes == expected.autonotes) << "Autonote book state changed";
    EXPECT_TRUE(actual.explored == expected.explored) << "Fully explored cells changed";
    EXPECT_TRUE(actual.glimpsed == expected.glimpsed) << "Partially explored cells changed";
    EXPECT_TRUE(actual.mapVariables == expected.mapVariables) << "Local event state changed";
    EXPECT_TRUE(actual.position == expected.position) << "Saved party position changed at publication";
    EXPECT_TRUE(actual.lastVisit == expected.lastVisit) << "Map visit time changed at publication";
    EXPECT_TRUE(actual.calendar == expected.calendar) << "Party calendar changed at publication";
    EXPECT_TRUE(actual.simulationTime == expected.simulationTime) << "Simulation clock changed at publication";
    EXPECT_EQ(actual.paused, expected.paused);
    EXPECT_EQ(actual.turnBased, expected.turnBased);
    EXPECT_TRUE(actual.rng == expected.rng) << "Incorrect gameplay RNG state at publication";
}

static void expectParkedMaps(const MM8SaveEnvelope &original, const MM8SaveEnvelope &resaved, const std::string &currentMap) {
    const auto currentDelta = currentMap.substr(0, currentMap.size() - 3) + "ddm";
    for (const auto &entry : original.entries()) {
        const auto name = ascii::toLower(entry.name);
        if (name != currentDelta && (name.ends_with(".ddm") || name.ends_with(".dlv")))
            EXPECT_TRUE(original.read(name).str() == resaved.read(name).str()) << "Parked map changed: " << name;
    }
}

static OriginalSaveState readOriginalSave(const Blob &bytes, GameTitle title) {
    OriginalSaveState result;
    if (title == GameTitle::MM8) {
        MM8SaveEnvelope envelope;
        deserialize(bytes, &envelope);
        MM8SessionHeader header;
        deserialize(envelope.read("header.bin"), &header);
        const MM8PartyRecord party(envelope.read("party.bin"));
        const auto globals = readMM8PartyGlobals(party);
        result.map = ascii::toLower(header.mapName());
        result.gold = globals.gold;
        result.food = globals.food;
        for (int index : party.activeRosterIndexes()) {
            const MM8CharacterRecord character = party.character(index);
            result.names.emplace_back(character.name());
            result.levels.push_back(character.baseLevel());
        }
    } else {
        const LodReader reader(Blob::share(bytes), LOD_ALLOW_DUPLICATES);
        SaveGameHeader_MM7 wireHeader;
        deserialize(reader.read("header.bin"), &wireHeader);
        SaveGameHeader header;
        reconstruct(wireHeader, &header);
        auto party = std::make_unique<Party_MM7>();
        deserialize(reader.read("party.bin"), party.get());
        result.map = ascii::toLower(header.locationName);
        result.gold = party->numGold;
        result.food = party->numFoodRations;
        for (const auto &character : party->characters) {
            const auto end = std::ranges::find(character.name, '\0');
            result.names.emplace_back(character.name.begin(), end);
            result.levels.push_back(character.level);
        }
    }
    return result;
}

static OriginalSaveState liveOriginalSave() {
    OriginalSaveState state;
    if (engine->_currentLoadedMapId != MAP_INVALID)
        state.map = ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    state.gold = pParty->GetGold();
    state.food = pParty->GetFood();
    for (const Character &character : pParty->pCharacters) {
        state.names.push_back(character.name);
        state.levels.push_back(character.uLevel);
    }
    return state;
}

static void expectOriginalSave(const OriginalSaveState &actual, const OriginalSaveState &expected) {
    EXPECT_TRUE(actual.map == expected.map) << "Loaded map differs from the original header";
    ASSERT_EQ(actual.names.size(), expected.names.size());
    EXPECT_TRUE(actual.names == expected.names) << "Loaded party names or order differ from the original party record";
    EXPECT_TRUE(actual.levels == expected.levels) << "Loaded base levels differ from the original party record";
    EXPECT_TRUE(actual.gold == expected.gold) << "Loaded gold differs from the original party record";
    EXPECT_TRUE(actual.food == expected.food) << "Loaded food differs from the original party record";
}

static void loadOriginalSaveThroughMenu(EngineController &game, std::string_view name, GameTitle title) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto slot = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(slot, slots.end()) << "Original-save slot is missing from the Load menu";
    ASSERT_LT(slot - slots.begin(), title == GameTitle::MM8 ? 10 : 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot - slots.begin()));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, name);
    ASSERT_TRUE(saveLoadMenu()->hasLoadableSelectedSlot()) << "Load menu refused the slot";
    game.pressGuiButton("LoadMenu_Load");
    if (title == GameTitle::MM8) {
        ASSERT_NO_FATAL_FAILURE(finishClassProfileLoad(game));
    } else {
        game.skipLoadingScreen();
        game.tick();
    }
}

static void saveOriginalCampaignAsNewSlot(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Slot0");
    game.tick(2);
    ASSERT_TRUE(saveLoadMenu()->selectedSlot().fileName.empty());
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    for (int frame = 0; frame < 3 && current_screen_type == SCREEN_SAVEGAME; ++frame)
        game.tick();
}

static void checkImportedRecord(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const MM8SaveEnvelope &original) {
    // The leader's panel text and paperdoll come from the imported body after loading through the menu.
    const MM8PartyRecord party(original.read("party.bin"));
    const MM8CharacterRecord leader = party.character(party.activeRosterIndexes().front());
    const auto &face = mm8PaperdollFaces().at(leader.face());
    ASSERT_TRUE(face.suppliedBody);
    const std::string body = "/" + ascii::toLower(face.model == 4 ? face.background : face.body);
    auto screens = tapes.screen();
    auto text = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(screens.back(), SCREEN_CHARACTERS);
    for (const auto &[tab, background] : {std::pair{"Stats", "fr_stats"}, std::pair{"Skills", "fr_skill"},
                                        std::pair{"Inventory", "fr_inven"}, std::pair{"Awards", "fr_award"}}) {
        SCOPED_TRACE(tab);
        game.pressGuiButton(fmt::format("CharacterWindow_{}", tab));
        game.tick();
        EXPECT_CONTAINS(quads.back(), (DrawnQuad{background, {0, 23}}));
        if (std::string_view(tab) == "Stats") {
            EXPECT_TRUE(text.back().contains([&](const DrawnText &line) { return line.text.find(leader.name()) != std::string::npos; }))
                << "Stats did not draw the imported leader's name";
        }
        if (std::string_view(tab) == "Inventory") {
            EXPECT_TRUE(quads.back().contains([&](const DrawnQuad &quad) { return quad.texture.ends_with(body); }))
                << "Inventory did not draw the imported leader's body";
        }
    }
    test.stopTaping();
}

static void exerciseOriginalSave(EngineController &game, TestController &test, CommonTapeRecorder &tapes, GameTitle title, std::string_view name) {
    const char *setting = title == GameTitle::MM8 ? "ENROTH_MM8_NATIVE_SAVE_DIR" : "ENROTH_MM7_NATIVE_SAVE_DIR";
    const char *directory = std::getenv(setting);
    if (!directory || !*directory)
        GTEST_SKIP() << "Set " << setting << " to the private directory containing the original saves";
    ASSERT_EQ(engine->gameTitle(), title);
    if (title == GameTitle::MM8)
        ASSERT_TRUE(mm8::startupSessionProfile()) << "Use the exact case filter with --gtest_also_run_disabled_tests to create an isolated MM8 profile";
    const std::filesystem::path root(directory);
    ASSERT_TRUE(root.is_absolute());
    const auto source = root / name;
    ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::symlink_status(source))) << "Original save file is missing";
    const Blob original = Blob::fromFile(source.string());
    const OriginalSaveState expected = readOriginalSave(original, title);
    ASSERT_FALSE(expected.names.empty());
    ASSERT_FALSE(expected.map.empty());
    MM8SaveEnvelope originalPacket;
    GameplayRandomState resetRng;
    std::vector<ImportedMM8Progress> checkpoints;
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    if (title == GameTitle::MM8) {
        ASSERT_TRUE(expected.map.ends_with(".odm"));
        deserialize(original, &originalPacket);
        ASSERT_TRUE(std::ranges::none_of(originalPacket.entries(), [](const auto &entry) {
            return ascii::noCaseStartsWith(entry.name, "ec8");
        }));
        auto *random = application->component<EngineRandomComponent>();
        resetRng.type = random->type();
        if (resetRng.type == RANDOM_ENGINE_MERSENNE_TWISTER)
            resetRng.mtState = MersenneTwisterRandomEngine().stateText();
        random->seed(37);
        ASSERT_NE(random->captureGameplayState(), resetRng);
        mm8::testing::setRestorePreEventCheckpoint([&] { checkpoints.push_back(liveMM8Progress()); });
    }
    const std::string staged = fmt::format("saves/{}", name);
    ASSERT_FALSE(ufs->exists(staged));
    ufs->write(staged, original);

    const auto state = tapes.custom(liveOriginalSave);
    const auto screen = tapes.custom([] { return current_screen_type; });
    const auto loadedSlot = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    const auto loadChoices = tapes.custom([] {
        auto *menu = dynamic_cast<GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get());
        if (current_screen_type != SCREEN_LOADGAME || !menu)
            return std::pair(size_t{0}, false);
        return std::pair(menu->slots().size(), menu->hasLoadableSelectedSlot());
    });
    const auto originalsListedForWriting = tapes.custom([] {
        return current_screen_type == SCREEN_SAVEGAME && std::ranges::any_of(saveLoadMenu()->slots(), [](const SavegameSlot &slot) {
            return slot.fileName.ends_with(".dod");
        });
    });
    test.startTaping();
    game.tick();

    auto &import = engine->config->gameplay.FixMM8OriginalSaveImport;
    const bool oldImport = import.value();
    MM_AT_SCOPE_EXIT(import.setValue(oldImport));
    if (title == GameTitle::MM8) {
        import.setValue(false);
        game.pressGuiButton("MainMenu_LoadGame");
        game.tick(3);
        ASSERT_EQ(screen.back(), SCREEN_LOADGAME);
        game.pressGuiButton("LoadMenu_Load");
        game.tick(2);
        EXPECT_EQ(screen.back(), SCREEN_LOADGAME);
        EXPECT_EQ(loadChoices, tape(std::pair(size_t{0}, false)));
        EXPECT_EQ(loadedSlot, tape(std::string()));
        EXPECT_TRUE(checkpoints.empty());
        game.pressGuiButton("LoadMenu_Cancel");
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        import.setValue(true);
    }

    ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, name, title));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_EQ(loadedSlot.back(), name);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(state.back(), expected));

    GameplayRandomState continuationRng;
    if (title == GameTitle::MM8) {
        ASSERT_EQ(checkpoints.size(), 1u);
        const auto native = readMM8Progress(originalPacket, expected.map, resetRng);
        ASSERT_NO_FATAL_FAILURE(expectMM8Progress(checkpoints.front(), native));
        game.pressGuiButton("Game_MapBook");
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_BOOKS);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_GAME);

        auto *random = application->component<EngineRandomComponent>();
        random->seed(123);
        continuationRng = random->captureGameplayState();
        ASSERT_NE(continuationRng, resetRng);
    }
    ASSERT_NO_FATAL_FAILURE(saveOriginalCampaignAsNewSlot(game));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    const std::string_view resaved = title == GameTitle::MM8 ? "save000.mm8" : "save001.mm7";
    const std::string resavedPath = fmt::format("saves/{}", resaved);
    ASSERT_TRUE(ufs->exists(resavedPath));
    EXPECT_EQ(loadedSlot.back(), title == GameTitle::MM8 ? resaved : name);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(readOriginalSave(ufs->read(resavedPath), title), expected));

    ImportedMM8Progress portProgress;
    if (title == GameTitle::MM8) {
        MM8SaveEnvelope portPacket;
        deserialize(ufs->read(resavedPath), &portPacket);
        MM8SessionHeader header;
        deserialize(portPacket.read("header.bin"), &header);
        EXPECT_TRUE(ascii::noCaseEquals(header.title(), "r"));
        EXPECT_EQ(originalsListedForWriting, tape(false));
        EXPECT_TRUE(readMM8SessionOwnerFeatures(portPacket).requiresFork);
        GameplayRandomState portRng;
        decodeMM8SessionRng(portPacket.read(MM8_SESSION_RNG_ENTRY), GameTitle::MM8, &portRng);
        EXPECT_NE(portRng, resetRng);
        EXPECT_EQ(portRng.type, continuationRng.type);
        portProgress = readMM8Progress(portPacket, expected.map, portRng);
        EXPECT_TRUE(portProgress.calendar == portProgress.lastVisit) << "Port capture did not rebase the current map visit";
        expectParkedMaps(originalPacket, portPacket, expected.map);
        auto *random = application->component<EngineRandomComponent>();
        random->seed(41);
        ASSERT_NE(random->captureGameplayState(), portRng);
    }
    ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, resaved, title));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_EQ(loadedSlot.back(), resaved);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(state.back(), expected));
    if (title == GameTitle::MM8) {
        ASSERT_EQ(checkpoints.size(), 2u);
        ASSERT_NO_FATAL_FAILURE(expectMM8Progress(checkpoints.back(), portProgress));
    }
    EXPECT_TRUE(ufs->read(staged).str() == original.str()) << "The staged original slot changed during import or round-trip";
    EXPECT_TRUE(Blob::fromFile(source.string()).str() == original.str()) << "The private original slot changed during import or round-trip";
    test.stopTaping();

    if (title == GameTitle::MM8) {
        const auto partyCalendar = readMM8PartyGlobals(MM8PartyRecord(originalPacket.read("party.bin"))).playingTimeTicks;
        MM8SessionHeader header;
        deserialize(originalPacket.read("header.bin"), &header);
        header.setPlayingTimeTicks(partyCalendar + Duration::fromDays(1).ticks());
        Blob changedHeader;
        serialize(header, &changedHeader);
        originalPacket.replace("header.bin", std::move(changedHeader));
        Blob stalePreview;
        serialize(originalPacket, &stalePreview);
        ufs->write("saves/calendar.dod", stalePreview);

        auto preview = tapes.allGUIWindowsText();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, "calendar.dod", title));
        test.stopTaping();
        EXPECT_EQ(loadedSlot.back(), "calendar.dod");
        ASSERT_EQ(checkpoints.size(), 3u);
        EXPECT_EQ(checkpoints.back().calendar, partyCalendar);
        const CivilTime date = Time::fromTicks(partyCalendar).toCivilTime();
        EXPECT_CONTAINS(preview.flatten(), fmt::format("{} {}:{:02} {}\n{} {} {}", localization->dayName(date.dayOfWeek - 1),
            date.hourAmPm, date.minute, localization->amPm(date.isPm), date.day, localization->monthName(date.month - 1), date.year));
        ASSERT_NO_FATAL_FAILURE(checkImportedRecord(game, test, tapes, originalPacket));
    }
}

GAME_TEST(MM8OriginalSaves, DISABLED_Autosave) {
    // A stale autosave preview date could block the party's saved calendar and world from loading.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "autosave.dod");
}

GAME_TEST(MM8OriginalSaves, DISABLED_FirstManualSave) {
    // A stale manual preview date could block the player from loading and continuing in a separate slot.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "save000.dod");
}

GAME_TEST(MM8OriginalSaves, DISABLED_SecondManualSave) {
    // A stale manual preview date could block a second native party roster and balances from loading.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "save002.dod");
}

GAME_TEST(MM8SaveSchema, DISABLED_OldNeutralMigratesAndFutureRngRefusesBackup) {
    // A newer required RNG owner silently loaded the previous backup.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(saveOriginalCampaignAsNewSlot(game));
    const auto modern = ufs->read("saves/save000.mm8");
    MM8SaveEnvelope packet;
    deserialize(modern, &packet);
    MM8ForkState fork;
    decodeMM8ForkState(packet.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    ASSERT_EQ(fork, makeMM8NeutralForkState(makeMM8NativeForkContext()));
    const auto expected = readOriginalSave(modern, GameTitle::MM8);

    packet.removeOwnedOptional(MM8_FORK_STATE_ENTRY);
    packet.removeOwnedOptional(MM8_SESSION_SCHEMA_ENTRY);
    Blob oldNeutral;
    serialize(packet, &oldNeutral);
    ufs->write("saves/save000.mm8", oldNeutral);

    const auto state = tapes.custom(liveOriginalSave);
    const auto screen = tapes.screen();
    const auto loadedSlot = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    const auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, "save000.mm8", GameTitle::MM8));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_EQ(loadedSlot.back(), "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(state.back(), expected));
    EXPECT_TRUE(ufs->read("saves/save000.mm8").str() == oldNeutral.str());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto migrated = ufs->read("saves/save000.mm8");
    deserialize(migrated, &packet);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresFork);
    decodeMM8ForkState(packet.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    EXPECT_EQ(fork, makeMM8NeutralForkState(makeMM8NativeForkContext()));
    EXPECT_TRUE(ufs->read("saves/save000.mm8.bak").str() == oldNeutral.str());

    std::string future(packet.read(MM8_SESSION_RNG_ENTRY).str());
    future[4] = 2;
    packet.replace(MM8_SESSION_RNG_ENTRY, Blob::fromString(std::move(future)));
    Blob futurePort;
    serialize(packet, &futurePort);
    ufs->write("saves/save001.mm8", futurePort);
    ufs->write("saves/save001.mm8.bak", migrated);
    packet.removeOwnedOptional(MM8_SESSION_RNG_ENTRY);
    Blob missingRng;
    serialize(packet, &missingRng);
    ufs->write("saves/save002.mm8", missingRng);

    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(screen.back(), SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    ASSERT_EQ(loadMenuRefusal("save000.mm8"), std::optional<std::string>(""));
    EXPECT_EQ(loadMenuRefusal("save002.mm8"), std::nullopt);
    const auto futureRow = std::ranges::find(slots, "save001.mm8", &SavegameSlot::fileName);
    ASSERT_NE(futureRow, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", futureRow - slots.begin()));
    game.tick();
    EXPECT_FALSE(saveLoadMenu()->hasLoadableSelectedSlot());
    game.pressGuiButton("LoadMenu_Load");
    game.tick(3);
    EXPECT_CONTAINS(texts.flatten(), "MM8 save needs a newer gameplay RNG reader");
    EXPECT_EQ(screen.back(), SCREEN_LOADGAME);
    EXPECT_TRUE(ufs->read("saves/save001.mm8").str() == futurePort.str());
    EXPECT_TRUE(ufs->read("saves/save001.mm8.bak").str() == migrated.str());
}

GAME_TEST(MM7OriginalSaves, ManualSaveControl) {
    // The MM7 Load menu restores and continues an original manual save.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM7, "save000.mm7");
}
