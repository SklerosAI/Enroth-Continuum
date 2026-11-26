#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Data/TileData.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6V5FirstMapLoadPreflight.h"
#include "Engine/MM6/MM6V5FullSessionPreflight.h"
#include "Engine/MM6/MM6V5SaveFields.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"
#include "Engine/mm7_data.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"

#include "MM6CampaignChain.h"

static std::filesystem::path ownerOnlyProfile() {
    const char *value = std::getenv("ENROTH_MM6_RESTART_PROFILE");
    if (!value || !*value)
        return {};
    const std::filesystem::path root = std::filesystem::canonical(std::filesystem::path(value));
    if (root.parent_path() != std::filesystem::canonical(std::filesystem::temp_directory_path()) ||
        !root.filename().string().starts_with("mm6-restart-") ||
        (std::filesystem::status(root).permissions() &
         (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) != std::filesystem::perms::none)
        throw std::runtime_error("MM6 new game test needs an owner-only system-temp profile");
    return root;
}

static bool enabled(std::string_view value) {
    const char *flag = std::getenv("ENROTH_MM6_NEW_GAME_ENABLE");
    return flag && std::string_view(flag) == value;
}

static std::vector<std::uint8_t> fileBytes(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static Vec3f slotPosition(const std::vector<std::uint8_t> &bytes) {
    const auto fields = std::unique_ptr<mm6::V5SaveFields>(new mm6::V5SaveFields(mm6::decodeV5Save(bytes, GameTitle::MM6)));
    const auto &position = fields->v4.v3.raw.core.party.position;
    return Vec3f(position[0], position[1], position[2]);
}

static void createPartyThroughInput(EngineController &game) {
    // Each character takes its first three optional skills, two of which fill the free slots, and up to three points
    // in every attribute, until the party has no points left.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
}

static void openSaveMenu(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
}

GAME_TEST(MM6NewGameHeadless, NewPartyEntersFirstMap) {
    // MM6 New Game stopped at an uncaught throw from the new-game save right after the creation screen.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    test.startTaping();
    auto screenTape = tapes.screen();
    auto mapTape = tapes.map();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(screenTape.back(), SCREEN_PARTY_CREATION);
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(mapTape.back(), pMapTable->GetMapInfo("oute3.odm"));
    EXPECT_FALSE(ufs->exists("saves"));
}

GAME_TEST(MM6NewGameHeadless, StartingGroundIsGrassInJanuary) {
    // New Sorpigal's grass was drawn as snow at the start of a new game, which begins in January.
    auto monthTape = tapes.custom([] { return pParty->uCurrentMonth; });
    auto snowTape = tapes.custom([] {
        if (uCurrentlyLoadedLevelType != LEVEL_OUTDOOR)
            return -1;
        int snow = 0;
        Pointi start = worldToGrid(pParty->pos);
        for (int y = start.y - 8; y <= start.y + 8; ++y)
            for (int x = start.x - 8; x <= start.x + 8; ++x)
                snow += pOutdoor->pTerrain.containsGrid({x, y}) && pOutdoor->pTerrain.tileDataByGrid({x, y}).textureName.starts_with("sno");
        return snow;
    });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    test.startTaping();
    game.tick();

    EXPECT_EQ(monthTape, tape(0));
    EXPECT_EQ(snowTape, tape(0));
}

GAME_TEST(MM6NewGameHeadless, PotbelloPaysForTheLetter) {
    // A new MM6 party carried no letter, so Andover Potbello in the New Sorpigal tavern never paid for it.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    auto goldTape = tapes.gold();
    auto letterTape = tapes.hasItem(static_cast<ItemId>(505));
    auto noteTape = tapes.questBit(static_cast<QuestBit>(81));
    auto paidTape = tapes.questBit(static_cast<QuestBit>(82));
    auto textTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();

    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-8784, -8690, 300), 0); // A Lonely Knight, facing its door.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressGuiButton("House_Npc1"); // Andover Potbello.
    game.tick();
    GUIButton *letterTopic = nullptr;
    for (GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id.starts_with("HouseNpcDialogue_Option") && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1))
            letterTopic = button;
    ASSERT_NE(letterTopic, nullptr);
    game.pressAndReleaseButton(BUTTON_LEFT, letterTopic->rect.center());
    game.tick();

    EXPECT_EQ(goldTape, tape(200, 1200));
    EXPECT_EQ(letterTape, tape(true)); // He reads it and gives it back.
    EXPECT_EQ(noteTape, tape(true, false));
    EXPECT_EQ(paidTape, tape(false, true));
    EXPECT_EQ(textTape.back(), pNPCTopics[engine->_globalEventMap.instruction(1, 4).data.text_id - 1].pText);
}

GAME_TEST(MM6NewGameHeadless, QuestBookShowsTheLetter) {
    // A new MM6 party started without quest bits 81 and 181, so the quest book didn't show the note about the letter
    // for Andover Potbello.
    auto noteTape = tapes.questBit(static_cast<QuestBit>(81));
    auto hiddenTape = tapes.questBit(static_cast<QuestBit>(181));
    auto textTape = tapes.allGUIWindowsText();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    test.startTaping();
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();

    EXPECT_EQ(noteTape, tape(true));
    EXPECT_EQ(hiddenTape, tape(true));
    EXPECT_TRUE(textTape.back().contains(pQuestTable[static_cast<QuestBit>(81)]));
}

GAME_TEST(MM6NewGameHeadless, ForgeChestHoldsTheHourglass) {
    // A new MM6 party started with MM7's Emerald Island quest bits, which MM6 dungeons read as their run-once flags, so
    // the Gharik's Forge chest opened its second copy without the Hourglass of Time.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    for (Character &character : pParty->pCharacters)
        character.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(30, MASTERY_MASTER)); // The chest's trap kills a new party.
    useMM6CampaignChainEventFace(game, engine->_currentLoadedMapId, 103); // Gharik's Forge, on its island.
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    auto hourglassTape = tapes.custom([] {
        return pGUIWindow_CurrentChest && static_cast<bool>(vChests[pGUIWindow_CurrentChest->chestId()].inventory.find(static_cast<ItemId>(433)));
    });
    auto takenTape = tapes.questBit(static_cast<QuestBit>(5));
    auto foundTape = tapes.questBit(static_cast<QuestBit>(183));
    test.startTaping();

    useMM6CampaignChainIndoorEventFace(game, 48); // The Hourglass chest.

    EXPECT_EQ(hourglassTape, tape(false, true));
    EXPECT_EQ(takenTape, tape(false, true));
    EXPECT_EQ(foundTape, tape(false, true));
}

GAME_TEST(MM6NewGameHeadless, DISABLED_NewPartySavesFromSaveMenu) {
    // A party made on the MM6 creation screen enters the first map and saves from the Save menu into a numbered slot.
    if (!enabled("strict-new-game-save"))
        GTEST_SKIP() << "Run only as the first new-game child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path slot = profile / "saves/save000.ec6";
    ASSERT_FALSE(std::filesystem::exists(slot));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    test.startTaping();
    auto screenTape = tapes.screen();
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    auto armedTape = tapes.custom([] { return mm6::isFirstMapManualSaveArmed(); });
    auto positionTape = tapes.custom([] { return pParty->pos; });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(screenTape.back(), SCREEN_PARTY_CREATION);
    createPartyThroughInput(game);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(mapTape.back(), pMapTable->GetMapInfo("oute3.odm"));

    openSaveMenu(game);
    ASSERT_EQ(screenTape.back(), SCREEN_SAVEGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 1); // Only the new save slot.
    game.doubleClickGuiButton("SaveMenu_Slot0");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_G);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(armedTape, tape(false, true));
    ASSERT_TRUE(std::filesystem::is_regular_file(slot));
    EXPECT_FALSE(std::filesystem::exists(profile / "saves/save000.ec6.bak"));
    const auto saved = fileBytes(slot);
    game.runGameRoutine([&] {
        EXPECT_NO_THROW((void) mm6::stageV5FirstMapLoadPreflight(saved, GameTitle::MM6));
        EXPECT_CONTAINS(positionTape, slotPosition(saved));
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    EXPECT_EQ(window->nativeHandle(), nullptr);
}

GAME_TEST(MM6NewGameHeadless, DISABLED_NewPartySlotLoadsAndSavesAgain) {
    // The slot a new MM6 party saved loads from the Load menu in a fresh process, and saving again after a step keeps
    // the first save as the backup.
    if (!enabled("strict-new-game-reload"))
        GTEST_SKIP() << "Run only after the new-game save child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path slot = profile / "saves/save000.ec6";
    const std::filesystem::path backup = profile / "saves/save000.ec6.bak";
    const auto saved = fileBytes(slot);
    ASSERT_FALSE(saved.empty());
    ASSERT_FALSE(std::filesystem::exists(backup));
    Vec3f savedPosition;
    game.runGameRoutine([&] {
        savedPosition = slotPosition(saved);
        mm6::testing::setNativeProfileRootForTest(profile);
    });

    test.startTaping();
    auto screenTape = tapes.screen();
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    auto positionTape = tapes.custom([] { return pParty->pos; });
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 2); // The autosave of the new party, then its slot.
    EXPECT_EQ(saveLoadMenu()->slots()[0].fileName, "autosave.ec6");
    EXPECT_EQ(saveLoadMenu()->slots()[1].fileName, "save000.ec6");
    EXPECT_EQ(saveLoadMenu()->slots()[1].header.name, "ng");
    game.pressGuiButton("LoadMenu_Slot1");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(mapTape.back(), pMapTable->GetMapInfo("oute3.odm"));
    ASSERT_EQ(positionTape.back(), savedPosition);

    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_NE(positionTape.back(), savedPosition); // The party walked forward.

    openSaveMenu(game);
    ASSERT_EQ(screenTape.back(), SCREEN_SAVEGAME);
    EXPECT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.ec6"); // The loaded slot is preselected.
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    const auto resaved = fileBytes(slot);
    EXPECT_NE(resaved, saved);
    EXPECT_EQ(fileBytes(backup), saved);
    game.runGameRoutine([&] {
        EXPECT_NO_THROW((void) mm6::stageV5FirstMapLoadPreflight(resaved, GameTitle::MM6));
        EXPECT_CONTAINS(positionTape, slotPosition(resaved));
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    EXPECT_EQ(window->nativeHandle(), nullptr);
}
