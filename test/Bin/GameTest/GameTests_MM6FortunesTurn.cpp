#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Evt/MM6ItemEventWrite.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ArtifactCollection.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/SaveLoad.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIRest.h"

#include "Library/Environment/Interface/Environment.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

#include "BookshelfForTest.h"

static constexpr std::uint32_t kMerlinLuck = 17; // Item luck that rolls artifact 404, Merlin, at tier 6.
static constexpr ItemId kMerlin = static_cast<ItemId>(404);
static constexpr MonsterId kGreatWyrm = static_cast<MonsterId>(39); // Loot is gold and a level 6 item of any kind.
static const Vec3f kTownHallDoor(-11090, -6536, 300); // New Sorpigal Town Hall, facing west.
static constexpr ItemId kGoldenPyramid = static_cast<ItemId>(472);
static const Vec3f kNajatTentDoor(-7300, -12048, 224); // Najat Ramadi's circus tent in Dragonsand, facing east.

struct ScopedEnv {
    // Sets a launch variable the way Atlas does, and clears it when the test is done with it.
    ScopedEnv(std::string_view name, std::string_view value) : name(name) {
        environment->setenv(this->name, std::string(value));
    }
    ~ScopedEnv() {
        environment->setenv(name, "");
    }
    std::string name;
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
};

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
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
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static int spawnWyrm(EngineController &game) {
    // A Great Wyrm at 1 HP in front of the party.
    const Vec3f ahead(std::cos(pParty->_viewYaw * std::numbers::pi / 1024), std::sin(pParty->_viewYaw * std::numbers::pi / 1024), 0);
    Actor *wyrm = game.spawnMonster(pParty->pos + ahead * 400, kGreatWyrm, SPAWN_DUMMY);
    wyrm->hp = 1;
    return wyrm->id;
}

static void killMonster(EngineController &game, int actorId) {
    // The party hits the monster until it dies and waits for it to fall.
    for (int frame = 0; frame < 300 && !pActors[actorId].IsNotAlive(); frame++) { // Blows can miss.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actorId].aiState != Dead; frame++) // The monster falls.
        game.tick();
}

static void killAndClickCorpse(EngineController &game, int actorId) {
    // The party kills the monster and clicks the corpse.
    killMonster(game, actorId);
    game.pointMouseAtActor(actorId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void clickButton(EngineController &game, std::string_view button) {
    game.hoverGuiButton(button);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static std::optional<MonsterLootOffer> shownOffer() {
    // What the Fortune's Turn popup offers, empty while it's closed.
    for (GUIWindow *window : lWindowList)
        if (const auto *popup = dynamic_cast<const GUIWindow_MonsterLoot *>(window))
            return popup->offer();
    return std::nullopt;
}

static std::optional<std::pair<int, ItemId>> shownLoot() {
    if (std::optional<MonsterLootOffer> offer = shownOffer())
        return std::pair(offer->gold, offer->item.itemId);
    return std::nullopt;
}

static std::vector<ItemId> carriedItems() {
    // Every item in the backpacks and on the cursor, sorted.
    std::vector<ItemId> result;
    for (const Character &character : pParty->pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            result.push_back(entry->itemId);
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        result.push_back(pParty->pPickedItem.itemId);
    std::ranges::sort(result);
    return result;
}

static std::vector<ItemId> newItems(const std::vector<ItemId> &before, const std::vector<ItemId> &after) {
    std::vector<ItemId> result;
    std::ranges::set_difference(after, before, std::back_inserter(result));
    return result;
}

static void pressSpaceAt(EngineController &game, Vec3f position, int viewYaw) {
    // Same map teleport, then Space at the door in front of the party.
    game.teleportTo(engine->_currentLoadedMapId, position, viewYaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

static void waitUntilTownHallOpens(EngineController &game) {
    // Waits in the rest screen an hour at a time until 10 am, when the Town Hall opens.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    while (pParty->GetPlayingTime().toCivilTime().hour < 10) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick(); // The hour passes.
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static void clickOption(EngineController &game, GUIWindow *window, std::string_view label) {
    // Left click in the middle of the shown house option with this line.
    ASSERT_NE(window, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : window->vButtons)
        if (button->id.contains("Dialogue_Option") && button->rect.h > 0 && button->label == label)
            center = button->rect.center();
    ASSERT_TRUE(center) << "No option " << label;
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

static void askJaniceForBounty(EngineController &game) {
    // The party enters the Town Hall, picks Janice and asks her about the bounty.
    pressSpaceAt(game, kTownHallDoor, 180);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    std::optional<Pointi> portrait;
    for (GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id.starts_with("House_Npc") && button->label.contains("Janice"))
            portrait = button->rect.center();
    ASSERT_TRUE(portrait);
    game.pressAndReleaseButton(BUTTON_LEFT, *portrait);
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), "Bounty Hunt");
}

static void tradePyramidWithNajat(EngineController &game) {
    // The party enters Najat Ramadi's circus tent and picks her pyramid trade.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), "Trade Pyramid for Armor");
}

static void leaveTownHall(EngineController &game) {
    for (int i = 0; i < 3 && current_screen_type != SCREEN_GAME; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    game.teleportTo(engine->_currentLoadedMapId, kTownHallDoor, 0);
}

static void killBountyMonster(EngineController &game) {
    // The party hits a dummy of this month's New Sorpigal bounty monster in front of it until it's dead.
    Actor *monster = game.spawnMonster(kTownHallDoor + Vec3f(200, 0, 0), pParty->monster_id_for_hunting[HOUSE_FIRST_TOWN_HALL], SPAWN_DUMMY);
    monster->hp = 1;
    game.pointMouseAtActor(monster->id);
    for (int attack = 0; attack < 1000 && monster->aiState != Dead; attack++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); frame++)
        game.tick(); // A door opens only for a character who has recovered from the fight.
}

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-save-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveFromMenu(EngineController &game) {
    // Saves into the new slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
}

static void loadFromEscapeMenu(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

GAME_TEST(MM6FortunesTurn, CorpseLootRerolls) {
    // With Fortune's Turn a dead monster's loot shows in a popup. Reroll rolls it again without marking the artifact it
    // showed, and Take gives the shown gold and item to the party and removes the corpse.
    for (bool reroll : {true, false}) {
        SCOPED_TRACE(fmt::format("reroll={}", reroll));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
        ScopedEnv artifacts("ENROTH_MM6_ALL_ARTIFACTS", "1");
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The wyrm breathes on the party.
        const int wyrmId = spawnWyrm(game);
        auto screenTape = tapes.screen();
        auto offerTape = tapes.custom([] { return shownLoot(); });
        auto goldTape = tapes.gold();
        auto itemsTape = tapes.custom([] { return carriedItems(); });
        auto wyrmTape = actorTapes.aiState(wyrmId);
        auto generatedTape = tapes.custom([] { return mm6::chestTitleState().generatedArtifactFlags[404 - 400]; });
        auto collectedTape = tapes.custom([] { return mm6::artifactCollection().collected[404 - 400]; });
        auto textTape = tapes.drawnTexts();
        test.startTaping();

        mm6::chestTitleState().lcgState = kMerlinLuck;
        killAndClickCorpse(game, wyrmId);
        if (reroll)
            clickButton(game, "MonsterLoot_Reroll");
        clickButton(game, "MonsterLoot_Take");

        EXPECT_EQ(screenTape.back(), SCREEN_GAME);
        EXPECT_CONTAINS(screenTape, SCREEN_MONSTER_LOOT);
        ASSERT_EQ(offerTape.size(), reroll ? 4 : 3);
        EXPECT_EQ(offerTape.front(), std::nullopt);
        EXPECT_EQ(offerTape[1]->second, kMerlin);
        EXPECT_EQ(offerTape.back(), std::nullopt);
        const std::pair<int, ItemId> taken = *offerTape[offerTape.size() - 2];
        if (reroll)
            EXPECT_NE(taken, *offerTape[1]);
        ASSERT_NE(taken.second, ITEM_NULL);
        EXPECT_EQ(goldTape, tape(200, 200 + taken.first));
        ASSERT_EQ(itemsTape.size(), 2);
        EXPECT_EQ(newItems(itemsTape.front(), itemsTape.back()), std::vector{taken.second});
        EXPECT_EQ(wyrmTape.back(), Removed);
        EXPECT_EQ(generatedTape, reroll ? tape(0) : tape(0, 1));
        EXPECT_EQ(collectedTape, reroll ? tape(0) : tape(0, 1));
        EXPECT_CONTAINS(textTape.flatten().map([](const DrawnText &text) { return text.text; }),
                        fmt::format("Gold: {}", offerTape[1]->first));
    }
}

GAME_TEST(MM6FortunesTurn, RetainedWyrmCorpseRerollsAfterRefillAndQuickLoad) {
    // A Great Wyrm's corpse whose loot nobody looked at stays through a refill and a quick load. Its popup still rolls
    // the loot when the party opens it, offers Merlin, rerolls and gives the loot once.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    const std::filesystem::path root = createTempProfile();
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(root); });
    MM_AT_SCOPE_EXIT(mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(root));
    startNewGameThroughInput(game);
    engine->config->debug.NoDamage.setValue(true); // The wyrm breathes on the party.
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f position = pParty->pos;
    const int yaw = pParty->_viewYaw * 90 / 512;
    const int wyrmId = spawnWyrm(game);
    auto wyrmCorpses = [] {
        return std::ranges::count_if(pActors, [](const Actor &actor) { return actor.aiState == Dead && actor.monsterInfo.id == kGreatWyrm; });
    };
    auto corpseTape = tapes.custom([=] { return engine->_currentLoadedMapId == map ? std::optional(wyrmCorpses()) : std::nullopt; });
    auto offerTape = tapes.custom([] { return shownLoot(); });
    auto itemsTape = tapes.custom([] { return carriedItems(); });
    test.startTaping();
    game.tick();

    killMonster(game, wyrmId);
    ScopedRollback refill(&pMapTable->pInfos[map].respawnIntervalDays, 0u);
    game.teleportTo(pMapTable->GetMapInfo("oracle.blv"), Vec3f(-1408, 900, -512), 90);
    game.teleportTo(map, position, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string save = getCurrentQuickSave();
    ASSERT_FALSE(save.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, save);
    const auto restored = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.aiState == Dead && actor.monsterInfo.id == kGreatWyrm; });
    ASSERT_NE(restored, pActors.end());
    game.teleportTo(map, restored->pos - Vec3f(280, 0, 0), 0);
    mm6::chestTitleState().lcgState = kMerlinLuck;
    game.pointMouseAtActor(restored->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    clickButton(game, "MonsterLoot_Reroll");
    clickButton(game, "MonsterLoot_Take");

    EXPECT_EQ(corpseTape, tape<std::optional<std::ptrdiff_t>>(0, 1, std::nullopt, 1, 0));
    ASSERT_EQ(offerTape.size(), 4);
    EXPECT_EQ(offerTape[1]->second, kMerlin);
    const std::pair<int, ItemId> taken = *offerTape[2];
    EXPECT_NE(taken, *offerTape[1]);
    ASSERT_NE(taken.second, ITEM_NULL);
    EXPECT_EQ(newItems(itemsTape.front(), itemsTape.back()), std::vector{taken.second});
}

GAME_TEST(MM6FortunesTurn, CorpseLootWithoutTheSwitch) {
    // Without the launch flag, or with the dice checkbox clicked off, a corpse gives its loot at once, as in MM6.
    for (bool flag : {false, true}) {
        SCOPED_TRACE(fmt::format("flag={}", flag));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", flag ? "1" : "0");
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The wyrm breathes on the party.
        const int wyrmId = spawnWyrm(game);
        auto screenTape = tapes.screen();
        auto checkboxTape = tapes.config(engine->config->gameplay.MM6MonsterLootRerollInGame);
        auto merlinTape = tapes.custom([] { return std::ranges::count(carriedItems(), kMerlin); });
        auto wyrmTape = actorTapes.aiState(wyrmId);
        test.startTaping();

        if (flag)
            clickButton(game, "MonsterLoot_InGameToggle");
        mm6::chestTitleState().lcgState = kMerlinLuck;
        killAndClickCorpse(game, wyrmId);

        EXPECT_EQ(checkboxTape, flag ? tape(true, false) : tape(true));
        EXPECT_FALSE(screenTape.contains(SCREEN_MONSTER_LOOT));
        EXPECT_EQ(merlinTape, tape(0, 1));
        EXPECT_CONTAINS(wyrmTape, Dead);
    }
}

GAME_TEST(MM6FortunesTurn, HangingCageItemRerolls) {
    // A hanging cage in the Abandoned Temple gives a random item once. With Fortune's Turn the item shows in a popup
    // that can reroll it, Take puts it on the cursor, and the cage gives nothing more. Without it the item goes on the
    // cursor at once.
    for (bool flag : {true, false}) {
        SCOPED_TRACE(fmt::format("flag={}", flag));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", flag ? "1" : "0");
        startNewGameThroughInput(game);
        game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(7596, 10368, -1850), 180); // East of the cage, facing it.
        auto screenTape = tapes.screen();
        auto offerTape = tapes.custom([] { return shownOffer() ? std::optional(shownOffer()->item.itemId) : std::nullopt; });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();

        constexpr int cage = 107; // Its event gives a level 1 item of any kind once.
        for (int click = 0; click < 2; click++) {
            game.pointMouseAtDecoration(cage);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (flag && click == 0) {
                clickButton(game, "MonsterLoot_Reroll");
                clickButton(game, "MonsterLoot_Take");
            }
        }

        if (flag) {
            ASSERT_EQ(offerTape.size(), 4);
            EXPECT_NE(offerTape[1], offerTape[2]);
            EXPECT_EQ(heldTape, tape(ITEM_NULL, *offerTape[2]));
            EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_MONSTER_LOOT, SCREEN_GAME));
        } else {
            EXPECT_EQ(offerTape, tape(std::optional<ItemId>()));
            ASSERT_EQ(heldTape.size(), 2);
            EXPECT_NE(heldTape.back(), ITEM_NULL);
            EXPECT_FALSE(screenTape.contains(SCREEN_MONSTER_LOOT));
        }
    }
}

GAME_TEST(MM6FortunesTurn, BountyRerolls) {
    // With Fortune's Turn Janice's monthly bounty shows in a popup that can reroll the monster. The deadline stays, and
    // once the monster is dead she pays without offering a reroll.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    startNewGameThroughInput(game);
    waitUntilTownHallOpens(game);
    auto screenTape = tapes.screen();
    auto bountyTape = tapes.custom([] { return pParty->monster_id_for_hunting[HOUSE_FIRST_TOWN_HALL]; });
    auto deadlineTape = tapes.custom([] { return pParty->PartyTimes.bountyHuntNextGenTime[HOUSE_FIRST_TOWN_HALL]; });
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto goldTape = tapes.gold();
    test.startTaping();

    askJaniceForBounty(game);
    clickButton(game, "MonsterLoot_Reroll");
    clickButton(game, "MonsterLoot_Take");
    leaveTownHall(game);
    killBountyMonster(game);
    askJaniceForBounty(game);
    leaveTownHall(game);

    ASSERT_EQ(bountyTape.size(), 4); // None, rolled, rerolled, claimed.
    const MonsterId rerolled = bountyTape[2];
    EXPECT_NE(bountyTape[1], rerolled);
    EXPECT_EQ(bountyTape.back(), MONSTER_INVALID);
    EXPECT_EQ(deadlineTape.size(), 2);
    EXPECT_EQ(screenTape.count(SCREEN_MONSTER_LOOT), 1);
    const std::string name = fmt::format("{::}{}{::}", colorTable.PaleCanary.tag(), pMonsterStats->infos[rerolled].name, colorTable.White.tag());
    EXPECT_CONTAINS(textTape, fmt::format("This month's bounty is on a {}.  Kill it and return before the end of the month to collect the {} gold reward.",
                                          name, 100 * pMonsterStats->infos[rerolled].level));
    EXPECT_EQ(goldTape, tape(200, 200 + 100 * pMonsterStats->infos[rerolled].level));
}

GAME_TEST(MM6FortunesTurn, SavesAfterThePopup) {
    // The game saves and loads after a Fortune's Turn corpse popup was taken or dismissed.
    for (bool take : {true, false}) {
        SCOPED_TRACE(fmt::format("take={}", take));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
        const std::filesystem::path profile = createTempProfile();
        MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
        game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
        MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
            mm6::disarmFirstMapManualSave();
            mm6::testing::setNativeProfileRootForTest({});
        }));

        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The wyrm breathes on the party.
        const int wyrmId = spawnWyrm(game);
        pActors[wyrmId].monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_5;
        pActors[wyrmId].monsterInfo.treasureType = RANDOM_ITEM_AMULET;
        pActors[wyrmId].monsterInfo.treasureDropChance = 100;
        auto offerTape = tapes.custom([] { return shownLoot(); });
        auto itemsTape = tapes.custom([] { return carriedItems(); });
        auto statusTape = tapes.statusBar();
        auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
        test.startTaping();
        game.tick();

        killAndClickCorpse(game, wyrmId);
        ASSERT_TRUE(offerTape.back());
        ASSERT_NE(offerTape.back()->second, ITEM_NULL);
        if (take) {
            clickButton(game, "MonsterLoot_Take");
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        saveFromMenu(game);
        game.goToMainMenu();
        startNewGameThroughInput(game);
        loadFromEscapeMenu(game, 1);

        EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
        EXPECT_EQ(slotTape, tape(false, true));
        ASSERT_EQ(offerTape.size(), 3);
        const auto offeredAmulets = itemsTape.map([id = offerTape[1]->second](const std::vector<ItemId> &items) {
            return static_cast<int>(std::ranges::count(items, id));
        }).unique();
        EXPECT_EQ(offeredAmulets, take ? tape(0, 1, 0, 1) : tape(0));
    }
}

GAME_TEST(MM6FortunesTurn, CircusPrizeTradeRerolls) {
    // With Fortune's Turn Najat Ramadi's pyramid trade shows its armor in a popup that can reroll it. The pyramid goes
    // once, and Take or Escape puts the shown armor on the cursor.
    for (bool take : {true, false}) {
        SCOPED_TRACE(fmt::format("take={}", take));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
        startNewGameThroughInput(game);
        game.teleportTo(pMapTable->GetMapInfo("outb3.odm"), kNajatTentDoor, 0);
        game.runGameRoutine([] { pParty->setHoldingItem(Item(kGoldenPyramid)); });
        auto screenTape = tapes.screen();
        auto offerTape = tapes.custom([] { return shownOffer() ? std::optional(shownOffer()->item.itemId) : std::nullopt; });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto pyramidTape = tapes.custom([] { return std::ranges::count(carriedItems(), kGoldenPyramid); });
        auto textTape = tapes.custom([] { return current_npc_text; });
        auto drawnTape = tapes.drawnTexts();
        test.startTaping();

        tradePyramidWithNajat(game);
        clickButton(game, "MonsterLoot_Reroll");
        if (take) {
            clickButton(game, "MonsterLoot_Take");
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }

        EXPECT_EQ(screenTape, tape(SCREEN_HOUSE, SCREEN_MONSTER_LOOT, SCREEN_HOUSE));
        ASSERT_EQ(offerTape.size(), 4); // Closed, rolled, rerolled, closed.
        EXPECT_NE(offerTape[1], offerTape[2]);
        EXPECT_TRUE(isArmor(pItemTable->items[*offerTape[1]].type));
        EXPECT_TRUE(isArmor(pItemTable->items[*offerTape[2]].type));
        EXPECT_EQ(heldTape, tape(kGoldenPyramid, ITEM_NULL, *offerTape[2]));
        EXPECT_EQ(pyramidTape, tape(1, 0));
        EXPECT_TRUE(textTape.back().contains("here's your armor!"));
        EXPECT_CONTAINS(drawnTape.flatten().map([](const DrawnText &text) { return text.text; }), "Circus prize trade");
    }
}

GAME_TEST(MM6FortunesTurn, CircusPrizeTradeWithoutTheSwitch) {
    // Without the launch flag Najat Ramadi's pyramid trade puts an armor on the cursor at once, as in MM6.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "0");
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("outb3.odm"), kNajatTentDoor, 0);
    game.runGameRoutine([] { pParty->setHoldingItem(Item(kGoldenPyramid)); });
    auto screenTape = tapes.screen();
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto textTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();

    tradePyramidWithNajat(game);

    EXPECT_EQ(screenTape, tape(SCREEN_HOUSE));
    ASSERT_EQ(heldTape.size(), 2);
    EXPECT_EQ(heldTape.front(), kGoldenPyramid);
    EXPECT_TRUE(isArmor(pItemTable->items[heldTape.back()].type));
    EXPECT_TRUE(textTape.back().contains("here's your armor!"));
}

GAME_TEST(MM6FortunesTurn, CircusPrizeTradeWithoutAPyramid) {
    // With Fortune's Turn on, Najat Ramadi still turns down a party without a pyramid and opens no popup.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("outb3.odm"), kNajatTentDoor, 0);
    auto screenTape = tapes.screen();
    auto itemsTape = tapes.custom([] { return carriedItems(); });
    auto textTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();

    tradePyramidWithNajat(game);

    EXPECT_EQ(screenTape, tape(SCREEN_HOUSE));
    EXPECT_EQ(itemsTape.size(), 1);
    EXPECT_TRUE(textTape.back().contains("you don't have a golden pyramid"));
}

GAME_TEST(MM6FortuneControls, CompactCheckboxesStayIndependent) {
    ScopedEnv fortune("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    ScopedEnv chests("ENROTH_MM6_CHEST_REROLL", "1");
    startNewGameThroughInput(game);
    const int actorId = spawnWyrm(game);
    pActors[actorId].aiState = Dead;
    auto texts = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int state : {3, 2, 0, 1, 3}) {
        const bool monsters = state & 1;
        const bool others = state & 2;
        if (engine->config->gameplay.MM6MonsterLootRerollInGame.value() != monsters)
            clickButton(game, "MonsterLoot_InGameToggle");
        if (engine->config->gameplay.MM6OtherLootRerollInGame.value() != others)
            clickButton(game, "OtherLoot_InGameToggle");
        game.tick();
        const auto hasQuad = [&](Pointi point) {
            return std::ranges::any_of(quads.back(), [point](const DrawnQuad &quad) { return quad.position == point; });
        };
        EXPECT_EQ(hasQuad({17, 455}), monsters); // Upper-right X belongs to the skull.
        EXPECT_EQ(hasQuad({17, 468}), others); // Lower-right X belongs to the chest.
        EXPECT_TRUE(hasQuad({4, 457})); // Skull outline.
        EXPECT_FALSE(hasQuad({5, 457})); // Skull eye socket.
        EXPECT_TRUE(hasQuad({5, 470})); // Chest lid, unlike the skull's hollow eye.
        EXPECT_EQ(pActors[actorId].canRerollLoot(), monsters);
        EXPECT_EQ(otherLootRerollSwitchedOn(), others);
        beginClickedLootCapture();
        EXPECT_EQ(captureClickedRandomLoot(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_ANY), others);
        finishClickedLootCapture();
        EXPECT_EQ(monsterLootPopupOpen(), others);
        if (others) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    const auto labels = texts.flatten().map([](const DrawnText &text) { return text.text; });
    EXPECT_FALSE(labels.contains("Monster loot"));
    EXPECT_FALSE(labels.contains("Chests & other loot"));
    for (int row = 0; row < 2; ++row) {
        const std::string_view id = row == 0 ? "MonsterLoot_InGameToggle" : "OtherLoot_InGameToggle";
        auto button = std::ranges::find(pPrimaryWindow->vButtons, id, &GUIButton::id);
        ASSERT_NE(button, pPrimaryWindow->vButtons.end());
        EXPECT_TRUE((*button)->label.contains(row == 0 ? "corpse" : "chests"));
        EXPECT_EQ((*button)->rect, Recti(2, 453 + row * 13, 25, 12));
        EXPECT_LE((*button)->rect.x + (*button)->rect.w, 28);
        EXPECT_LE((*button)->rect.y + (*button)->rect.h, 480);
    }
}

GAME_TEST(MM6FortunesTurn, BookshelfBooksRerollWithoutSpendingExtraUses) {
    // Gharik's bookshelf granted fixed books outside Fortune's random-item hook. Rerolls must not spend its four uses.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    engine->config->debug.NoDamage.setValue(true);
    startNewGameThroughInput(game);
    engine->config->gameplay.MM6MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM6OtherLootRerollInGame.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d18.blv"), Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
    auto usesTape = tapes.custom([] {
        if (pIndoor->mm6DeltaBytes.empty())
            return -1;
        MM6MapByteState state(pIndoor->mm6DeltaBytes);
        int uses = 0;
        while (uses < 5 && state.compare(106, uses + 1))
            ++uses;
        return uses;
    });
    auto itemsTape = tapes.custom([] { return carriedItems().size(); });
    auto identitiesTape = tapes.custom([] { return carriedItems(); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto screenTape = tapes.screen();
    test.startTaping();
    for (int use = 0; use < 4; ++use) {
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
        if (use == 1)
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        else
            game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_TRUE(shownOffer());
        if (use == 0) {
            game.pressAndReleaseKey(PlatformKey::KEY_F5);
            game.tick();
            ASSERT_TRUE(monsterLootPopupOpen());
            for (int slot = 0; slot < 5; ++slot)
                EXPECT_FALSE(std::filesystem::exists(profile / fmt::format("saves/quicksave{}.ec6", slot)));
        }
        constexpr std::array<ItemId, 6> expectedBooks = {
            static_cast<ItemId>(349), static_cast<ItemId>(359), static_cast<ItemId>(362),
            static_cast<ItemId>(372), static_cast<ItemId>(353), static_cast<ItemId>(350)
        };
        std::set<ItemId> books;
        for (int choice = 0; choice < 6; ++choice) {
            bookshelf_test::ScopedBookshelfRng rng({choice});
            clickButton(game, "MonsterLoot_Reroll");
            EXPECT_TRUE(rng.consumed());
            ASSERT_TRUE(shownOffer());
            const Item book = shownOffer()->item;
            EXPECT_EQ(book.itemId, expectedBooks[choice]);
            EXPECT_EQ(pItemTable->items[book.itemId].type, ITEM_TYPE_BOOK);
            ASSERT_TRUE(book.mm6RawRecord);
            EXPECT_EQ(book.mm6RawRecord->word(0), std::to_underlying(book.itemId));
            books.insert(book.itemId);
            EXPECT_EQ(usesTape.back(), use + 1);
        }
        EXPECT_EQ(books.size(), 6u);
        if (use < 3) {
            clickButton(game, "MonsterLoot_Take");
            EXPECT_CONTAINS(books, heldTape.back());
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        EXPECT_FALSE(monsterLootPopupOpen());
    }
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(usesTape, tape(0, 1, 2, 3, 4));
    EXPECT_EQ(itemsTape.delta(), 3);
    EXPECT_CONTAINS(screenTape, SCREEN_MONSTER_LOOT);
    const auto savedItems = identitiesTape.back();
    const ItemId savedHeld = heldTape.back();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);
    EXPECT_EQ(usesTape.back(), 4);
    EXPECT_EQ(itemsTape.back(), itemsTape[0] + 3);
    EXPECT_EQ(identitiesTape.back(), savedItems);
    EXPECT_EQ(heldTape.back(), savedHeld);
    ASSERT_TRUE(pParty->pPickedItem.mm6RawRecord);
    EXPECT_EQ(pParty->pPickedItem.mm6RawRecord->word(0), std::to_underlying(savedHeld));
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
}

GAME_TEST(MM6FortunesTurn, BookshelfWithoutLaunchOrOtherLootSwitchStaysVanilla) {
    // A launch flag and the other-loot checkbox are both required. The monster checkbox does not enable shelves.
    for (int mode : {0, 1}) {
        SCOPED_TRACE(mode);
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", mode == 0 ? "0" : "1");
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.NoDamage.setValue(true);
        startNewGameThroughInput(game);
        engine->config->gameplay.MM6MonsterLootRerollInGame.setValue(true);
        engine->config->gameplay.MM6OtherLootRerollInGame.setValue(mode == 0);
        game.teleportTo(pMapTable->GetMapInfo("d18.blv"), Vec3f(), 0);
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
        auto screenTape = tapes.screen();
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(screenTape, tape(SCREEN_GAME));
        ASSERT_NE(heldTape.back(), ITEM_NULL);
        EXPECT_EQ(pItemTable->items[heldTape.back()].type, ITEM_TYPE_BOOK);
    }
}

GAME_TEST(MM6FortunesTurn, BookshelfTakeWithFullInventoriesPreservesHeldItemOnGround) {
    // A native-backed shelf claim must preserve the previous cursor item when no backpack has space.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("d18.blv"), Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
    Item ring;
    for (int id = 1; id <= 580; ++id) {
        if (pItemTable->items[static_cast<ItemId>(id)].type == ITEM_TYPE_RING) {
            ring = mm6::makeEventItem(17, id);
            break;
        }
    }
    ASSERT_NE(ring.itemId, ITEM_NULL);
    for (Character &character : pParty->pCharacters)
        while (character.inventory.tryAdd(ring)) {}
    pParty->setHoldingItem(ring);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto ground = tapes.custom([id = ring.itemId] {
        int count = 0;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.containing_item.itemId == id)
                ++count;
        return count;
    });
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_TRUE(shownOffer());
    const ItemId book = shownOffer()->item.itemId;
    EXPECT_EQ(held, tape(ring.itemId));
    clickButton(game, "MonsterLoot_Take");
    EXPECT_EQ(held, tape(ring.itemId, book));
    EXPECT_EQ(ground.delta(), 1);
    EXPECT_FALSE(monsterLootPopupOpen());
}

GAME_TEST(MM6FortunesTurn, BookshelfKeepsInactiveEventRecipientAndRandomOrder) {
    // With nobody active, staging a book must retain the native stand-in draw and its cursor-relocation recipient.
    constexpr ItemId herb = static_cast<ItemId>(160);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.NoDamage.setValue(true);
        startNewGameThroughInput(game);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        game.teleportTo(pMapTable->GetMapInfo("d18.blv"), Vec3f(), 0);
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 62));
        for (Character &character : pParty->pCharacters)
            character.inventory.clear();
        for (int index : {0, 1})
            pParty->pCharacters[index].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
        game.tick();
        for (int attack = 0; attack < 2; ++attack) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        ASSERT_FALSE(pParty->hasActiveCharacter());
        pParty->setHoldingItem(mm6::makeEventItem(17, std::to_underlying(herb)));
        auto first = tapes.custom([=] { return static_cast<int>(std::ranges::distance(pParty->pCharacters[0].inventory.entries(herb))); });
        auto chosen = tapes.custom([=] { return static_cast<int>(std::ranges::distance(pParty->pCharacters[3].inventory.entries(herb))); });
        auto active = tapes.activeCharacterIndex();
        test.startTaping();
        {
            bookshelf_test::ScopedBookshelfRng rng({0}, fixed ? std::optional<int>(1) : std::nullopt);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            ASSERT_TRUE(monsterLootPopupOpen());
            EXPECT_TRUE(rng.consumed());
            EXPECT_EQ(rng.bounds(), fixed ? (std::vector<int>{6, 2}) : (std::vector<int>{6}));
        }
        {
            bookshelf_test::ScopedBookshelfRng rng({1});
            clickButton(game, "MonsterLoot_Reroll");
            EXPECT_EQ(rng.bounds(), (std::vector<int>{6}));
        }
        clickButton(game, "MonsterLoot_Take");
        EXPECT_EQ(first, fixed ? tape(0) : tape(0, 1));
        EXPECT_EQ(chosen, fixed ? tape(0, 1) : tape(0));
        EXPECT_EQ(active, tape(-1));
    }
}

GAME_TEST(MM6FortunesTurn, MixedBookshelfKeepsItsNativeItemsAndFourUses) {
    // The developer area's actual Shelves include equipment and a reagent, not just spellbooks.
    ScopedEnv mod("ENROTH_MM6_MONSTER_LOOT_REROLL", "1");
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("znwc.blv"), Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 60));
    auto uses = tapes.custom([] {
        MM6MapByteState state(pIndoor->mm6DeltaBytes);
        int count = 0;
        while (count < 5 && state.compare(105, count + 1))
            ++count;
        return count;
    });
    auto items = tapes.custom([] { return carriedItems().size(); });
    test.startTaping();
    constexpr std::array<ItemId, 6> expected = {
        static_cast<ItemId>(1), static_cast<ItemId>(15), static_cast<ItemId>(58),
        static_cast<ItemId>(161), static_cast<ItemId>(309), static_cast<ItemId>(94)
    };
    for (int use = 0; use < 4; ++use) {
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 60));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_TRUE(shownOffer());
        for (int edge = 0; edge < 6; ++edge) {
            bookshelf_test::ScopedBookshelfRng rng({edge});
            clickButton(game, "MonsterLoot_Reroll");
            ASSERT_TRUE(shownOffer());
            EXPECT_TRUE(rng.consumed());
            EXPECT_EQ(shownOffer()->item.itemId, expected[edge]);
            ASSERT_TRUE(shownOffer()->item.mm6RawRecord);
            EXPECT_EQ(shownOffer()->item.mm6RawRecord->word(0), std::to_underlying(expected[edge]));
            EXPECT_EQ(uses.back(), use + 1);
        }
        clickButton(game, "MonsterLoot_Take");
        EXPECT_EQ(pParty->pPickedItem.itemId, expected.back());
    }
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 60));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(uses, tape(0, 1, 2, 3, 4));
    EXPECT_EQ(items.delta(), 4);

    pParty->takeHoldingItem();
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 66));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen()); // The adjacent Desk is a separate armor lottery.
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
}
