#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"
#include "Engine/Objects/Actor.h"

namespace {
void quiesceNativeEncounterFixture() {
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Complete native map rows remain present for ordinary persistence.
}
void travelWithoutEncounters(EngineController &game, std::string_view destination) {
    quiesceNativeEncounterFixture();
    ASSERT_NO_FATAL_FAILURE(chest_bulk::travel(game, destination));
    quiesceNativeEncounterFixture();
}
} // namespace

GAME_TEST(MM8ChestBulkProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    // Keep complete native map material loaded. Only existing actor activity is a declared encounter fixture.
    engine->config->debug.NoActors.setValue(false);
    chest_bulk::createCaster(game);
    quiesceNativeEncounterFixture();
    pParty->pCharacters[0].inventory.clear(); // Declared capacity fixture before acquiring either chest's contents.
    chest_bulk::prepareTelekinesis();
    chest_bulk::openIsland(game);
    // Native opaque-byte fixture follows an actually acquired source item through bag/save/map continuation.
    bool tagged = false;
    for (auto entry : vChests[0].inventory.entries()) {
        if (!entry->isGold()) {
            ASSERT_TRUE(entry->mm8RawRecord);
            entry->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB7);
            tagged = true;
            break;
        }
    }
    ASSERT_TRUE(tagged);
    chest_bulk::takeAllIntoPack(game, 0);
    const auto emptiedIsland = chest_bulk::bytes(chest_bulk::wire(0));
    chest_bulk::close(game);
    travelWithoutEncounters(game, "d05.blv");
    const int mana = pParty->pCharacters[0].mana;
    chest_bulk::castAtTempleChest(game);
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20);
    const auto sprung = chest_bulk::bytes(chest_bulk::wire(kTempleChest));
    waitForTrapEffect(game);
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 40);
    chest_bulk::close(game);
    // Park/return is an ordinary original map exit. No refill-time forcing or replacement map/event program.
    travelWithoutEncounters(game, "out01.odm");
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), emptiedIsland);
    travelWithoutEncounters(game, "d05.blv");
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    saveClassProfile(game, true);
    const auto saved = chest_bulk::saved("save000.mm8");
    ASSERT_TRUE(saved->indoorDelta());
    EXPECT_EQ(chest_bulk::bytes(saved->indoorDelta()->chests.at(kTempleChest)), sprung);
    chest_bulk::expectLoadedParty(saved->party());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ChestBulkProfile, DISABLED_ContinueProfile) {
    engine->config->debug.NoActors.setValue(false);
    const auto saved = chest_bulk::saved("save000.mm8");
    ASSERT_TRUE(saved->indoorDelta());
    const auto sprung = chest_bulk::bytes(saved->indoorDelta()->chests.at(kTempleChest));
    const auto files = chest_bulk::files();
    loadClassProfile(game, "save000.mm8");
    quiesceNativeEncounterFixture();
    chest_bulk::expectLoadedParty(saved->party());
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    EXPECT_FALSE(vChests[kTempleChest].Trapped());
    chest_bulk::castAtTempleChest(game); // A third real cast opens the saved sprung chest; no trap or refund.
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_EQ(pParty->pCharacters[0].mana, saved->party().pCharacters[0].mana - 20);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    chest_bulk::takeAllIntoPack(game, kTempleChest);
    const auto empty = chest_bulk::bytes(chest_bulk::wire(kTempleChest));
    chest_bulk::close(game);
    chest_bulk::expectFiles(files); // Load, cast and acquisition do not rewrite the incoming slot.
    chest_bulk::quicksave(game);
    const auto quick = chest_bulk::saved("quicksave0.mm8");
    EXPECT_EQ(chest_bulk::bytes(quick->indoorDelta()->chests.at(kTempleChest)), empty);
    chest_bulk::expectLoadedParty(quick->party());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), *files.at("saves/save000.mm8"));
}

GAME_TEST(MM8ChestBulkProfile, DISABLED_VerifyRetainedProfile) {
    engine->config->debug.NoActors.setValue(false);
    const auto saved = chest_bulk::saved("quicksave0.mm8");
    ASSERT_TRUE(saved->indoorDelta());
    const auto files = chest_bulk::files();
    loadClassProfile(game, "quicksave0.mm8");
    quiesceNativeEncounterFixture();
    chest_bulk::expectLoadedParty(saved->party());
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)),
        chest_bulk::bytes(saved->indoorDelta()->chests.at(kTempleChest)));
    chest_bulk::waitForActor(game);
    standAtEventFace(game, 85);
    pressSpace(game); // Ordinary touch after all loot is gone opens the same empty chest without another spell.
    ASSERT_EQ(chestWindow(), kTempleChest);
    const auto owned = chest_bulk::pack(*pParty);
    const auto gold = pParty->GetGold();
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)),
        chest_bulk::bytes(saved->indoorDelta()->chests.at(kTempleChest)));
    chest_bulk::close(game);
    travelWithoutEncounters(game, "out01.odm");
    chest_bulk::openIsland(game);
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold); // Both native map owners remain depleted across a second process boundary.
    chest_bulk::expectFiles(files);
}
