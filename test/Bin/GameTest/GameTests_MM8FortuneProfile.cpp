#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "GUI/GUIButton.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static constexpr std::string_view fortuneChestKey = "out01.odm:chest:0";
static constexpr ItemId fortuneAuthoredItem = static_cast<ItemId>(618);

struct FortuneChestReceipt {
    int type = 0;
    int flags = 0;
    std::array<std::string, 140> items;
    std::array<int16_t, 140> matrix = {};
    bool operator==(const FortuneChestReceipt &) const = default;
};

static FortuneChestReceipt receiptOf(const Chest_MM7 &wire) {
    FortuneChestReceipt result;
    result.type = wire.chestTypeId;
    result.flags = wire.flags;
    for (int index = 0; index < 140; ++index)
        result.items[index] = std::string(reinterpret_cast<const char *>(&wire.items[index]), sizeof(Item_MM7));
    result.matrix = wire.inventoryMatrix;
    return result;
}

static FortuneChestReceipt liveChest() {
    Chest_MM7 wire;
    captureMM8Chest(vChests.at(0), engine->_mm8SessionResources->view().inventory, &wire);
    return receiptOf(wire);
}

static MM8ForkState forkOf(const Party &party) {
    auto result = captureMM8ForkState(party, MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    std::ranges::sort(result.characters, {}, &MM8ForkCharacterState::instanceId);
    return result;
}

static std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("Fortune continuation requires its admitted disposable native profile");
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("Fortune continuation requires the valid primary slot");
    return std::move(candidate->session);
}

static FortuneChestReceipt savedChest(const MM8StagedSession &session) {
    if (!session.outdoorDelta() || session.header().mapName() != "out01.odm")
        throw Exception("Fortune continuation requires its Dagger Wound chest checkpoint");
    return receiptOf(session.outdoorDelta()->chests.at(0));
}

static void openFortuneChest(EngineController &game) {
    // Actual first-map face interaction, shared with the regular Fortune controls.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
}

static void loadFortuneProfile(EngineController &game, std::string_view name, const MM8StagedSession &expected) {
    bool observed = false;
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    game.runGameRoutine([&] {
        // Observe the ordinary loader after native publication/RNG restore and before map callbacks.
        // This hook changes no owner, RNG state or event result.
        mm8::testing::setRestorePreEventCheckpoint([&] {
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), expected.rng());
            EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
            EXPECT_EQ(liveChest(), savedChest(expected));
            observed = true;
        });
    });
    loadClassProfile(game, name);
    ASSERT_TRUE(observed);
    EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
    EXPECT_EQ(liveChest(), savedChest(expected));
}

static void expectForkVersion(const MM8StagedSession &session, unsigned version) {
    const auto leaf = session.originalPacket().read(MM8_FORK_STATE_ENTRY);
    ASSERT_GE(leaf.size(), 8u);
    const auto bytes = leaf.str();
    EXPECT_EQ(static_cast<unsigned char>(bytes[4]), version);
    EXPECT_EQ(bytes.substr(5, 3), std::string(3, '\0'));
    MM8ForkState decoded;
    decodeMM8ForkState(leaf, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded, forkOf(session.party()));
}

GAME_TEST(MM8FortuneProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::chestRerollEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries(fortuneAuthoredItem)), 0);
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    const auto fork = forkOf(*pParty);
    ASSERT_TRUE(fork.fortune.chests.contains(std::string(fortuneChestKey)));
    const auto authored = vChests[0].inventory.find(fortuneAuthoredItem);
    ASSERT_TRUE(authored);
    const int fixed = authored.index();
    const std::string original = liveChest().items[fixed];
    const auto beforeReroll = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), beforeReroll);
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(liveChest().items[fixed], original);
    ASSERT_TRUE(Chest::canReroll(0));
    const auto chest = liveChest();
    game.pressGuiButton("Chest_Exit");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto session = saved("save000.mm8");
    EXPECT_EQ(forkOf(session->party()), fork);
    EXPECT_EQ(savedChest(*session), chest);
    EXPECT_EQ(liveChest(), chest);
    ASSERT_NO_FATAL_FAILURE(expectForkVersion(*session, 2));
    // The same native identity bank without extension state still uses and decodes the established v1 owner.
    MM8ForkState neutral = fork;
    neutral.fortune = {};
    Blob v1;
    encodeMM8ForkState(neutral, GameTitle::MM8, &v1);
    ASSERT_GE(v1.size(), 8u);
    EXPECT_EQ(static_cast<unsigned char>(v1.str()[4]), 1u);
    MM8ForkState decoded;
    decodeMM8ForkState(v1, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded, neutral);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::chestRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto session = saved("save000.mm8");
    ASSERT_TRUE(session->party().mm8Fortune.chests.contains(std::string(fortuneChestKey)));
    ASSERT_NO_FATAL_FAILURE(loadFortuneProfile(game, "save000.mm8", *session));
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_FALSE(Chest::canReroll(0));
    EXPECT_EQ(std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_Reroll", &GUIButton::id),
              pGUIWindow_CurrentChest->vButtons.end());
    const auto fork = forkOf(*pParty);
    const auto chest = liveChest();
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_FALSE(Chest::reroll(0));
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(liveChest(), chest);
    game.pressGuiButton("Chest_Exit");
    game.tick();
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneProfile, DISABLED_ResaveProfile) {
    // A chest receipt loaded from a save should still identify the loot it lays out, and save again with that flag.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::chestRerollEnabled(GameTitle::MM8));
    const auto session = saved("save000.mm8");
    ASSERT_TRUE(session->party().mm8Fortune.chests.at(std::string(fortuneChestKey)).identifiesLoot);
    ASSERT_NO_FATAL_FAILURE(loadFortuneProfile(game, "save000.mm8", *session));
    auto needingTape = tapes.custom([] { return gridItemsNeedingIdentification(0); });
    auto unidentifiedTape = tapes.custom([] { return gridItemsNeedingIdentification(0, false); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    const auto fork = forkOf(*pParty);
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    for (int i = 0; i < 20 && gridItemsNeedingIdentification(0) == 0; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }
    ASSERT_GT(needingTape.back(), 0);
    EXPECT_EQ(unidentifiedTape, tape(0));
    ASSERT_TRUE(Chest::canReroll(0));
    const auto chest = liveChest();
    game.pressGuiButton("Chest_Exit");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto resaved = saved("save000.mm8");
    EXPECT_EQ(forkOf(resaved->party()), fork);
    EXPECT_EQ(savedChest(*resaved), chest);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::chestRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto session = saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadFortuneProfile(game, "save000.mm8", *session));
    auto needingTape = tapes.custom([] { return gridItemsNeedingIdentification(0); });
    auto unidentifiedTape = tapes.custom([] { return gridItemsNeedingIdentification(0, false); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    const auto fork = forkOf(*pParty);
    const auto beforeReroll = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), beforeReroll);
    // The chest's shipped flag that identifies its loot is gone after the first layout. Only its saved receipt has it.
    for (int i = 0; i < 20 && gridItemsNeedingIdentification(0) == 0; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }
    ASSERT_GT(needingTape.back(), 0);
    EXPECT_EQ(unidentifiedTape, tape(0));
    EXPECT_EQ(forkOf(*pParty), fork);
    const auto item = vChests[0].inventory.find(fortuneAuthoredItem);
    ASSERT_TRUE(item);
    ASSERT_EQ(item.zone(), INVENTORY_ZONE_GRID);
    clickChestCell(game, 0, item.geometry().topLeft());
    ASSERT_EQ(pParty->pPickedItem.itemId, fortuneAuthoredItem);
    ASSERT_FALSE(Chest::canReroll(0));
    MM8ForkState claimed = fork;
    claimed.fortune.chests.erase(std::string(fortuneChestKey));
    EXPECT_EQ(forkOf(*pParty), claimed);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    game.pressGuiButton("Chest_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto chest = liveChest();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = saved("quicksave0.mm8");
    EXPECT_EQ(forkOf(quick->party()), claimed);
    EXPECT_EQ(savedChest(*quick), chest);
    EXPECT_EQ(std::ranges::distance(quick->party().pCharacters[0].inventory.entries(fortuneAuthoredItem)), 1);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8FortuneProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::chestRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto first = saved("save000.mm8");
    const auto quick = saved("quicksave0.mm8");
    MM8ForkState claimed = forkOf(first->party());
    ASSERT_EQ(claimed.fortune.chests.erase(std::string(fortuneChestKey)), 1u);
    EXPECT_EQ(forkOf(quick->party()), claimed);
    ASSERT_NO_FATAL_FAILURE(loadFortuneProfile(game, "quicksave0.mm8", *quick));
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    EXPECT_FALSE(Chest::canReroll(0));
    EXPECT_FALSE(vChests[0].inventory.find(fortuneAuthoredItem));
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries(fortuneAuthoredItem)), 1);
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_FALSE(Chest::reroll(0));
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    EXPECT_EQ(liveChest(), savedChest(*quick));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
