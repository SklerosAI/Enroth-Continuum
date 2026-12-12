#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"

#include "Engine/Tables/ItemTable.h"
#include "Engine/mm7_data.h"

GAME_TEST(MM8ChestBulk, TakeAllMovesNativeRecordsAndGoldExactlyOnce) {
    createClassProfileHero(game);
    // Explicit capacity fixture: retire starting equipment before this transaction; retain all actual chest loot.
    pParty->pCharacters[0].inventory.clear();
    chest_bulk::openIsland(game);
    Item gold;
    mm8::setItemIdIntoNull(&gold, static_cast<ItemId>(188)); // Declared native medium-gold witness, not rolled loot.
    gold.goldAmount = 137;
    const auto position = vChests[0].inventory.findSpace(gold);
    ASSERT_TRUE(position);
    vChests[0].inventory.add(*position, gold);
    // Unknown native metadata is a retention witness, not a new gameplay flag.
    bool tagged = false;
    for (auto entry : vChests[0].inventory.entries()) {
        if (!entry->isGold()) {
            ASSERT_TRUE(entry->mm8RawRecord);
            entry->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB7);
            entry->mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
            tagged = true;
            break;
        }
    }
    ASSERT_TRUE(tagged);
    const auto beforeGold = pParty->GetGold();
    chest_bulk::takeAllIntoPack(game, 0);
    EXPECT_GE(pParty->GetGold(), beforeGold + 137);
    chest_bulk::close(game);
    chest_bulk::openIsland(game);
    const auto before = chest_bulk::bytes(chest_bulk::wire(0));
    const auto owned = chest_bulk::pack(*pParty);
    const auto goldAfter = pParty->GetGold();
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), before);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), goldAfter);
}

GAME_TEST(MM8ChestBulk, FullPackStopsAtOneCursorOwnerAndHeldCursorRefusesReplay) {
    createClassProfileHero(game);
    // Native-backed amber fills every remaining backpack cell; the shipped chest is left intact.
    while (mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(180))) {}
    chest_bulk::openIsland(game);
    const auto pack = chest_bulk::pack(*pParty);
    auto expectedChest = chest_bulk::wire(0);
    uint32_t gold = static_cast<uint32_t>(pParty->GetGold());
    std::optional<MM8ItemRecord> expectedCursor;
    for (auto entry : vChests[0].inventory.entries()) {
        chest_bulk::erase(&expectedChest, entry.index());
        if (entry->isGold()) {
            gold += static_cast<uint32_t>(entry->goldAmount);
        } else {
            expectedCursor = chest_bulk::raw(*entry);
            break; // Native bulk stops immediately, including any gold/items still later in physical-record order.
        }
    }
    ASSERT_TRUE(expectedCursor);
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::raw(pParty->pPickedItem), *expectedCursor);
    EXPECT_EQ(chest_bulk::pack(*pParty), pack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), gold);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chest_bulk::bytes(expectedChest));
    chest_bulk::takeAll(game); // Occupied cursor refuses, rather than withdrawing a second source record.
    EXPECT_EQ(chest_bulk::raw(pParty->pPickedItem), *expectedCursor);
    EXPECT_EQ(chest_bulk::pack(*pParty), pack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), gold);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chest_bulk::bytes(expectedChest));
}

GAME_TEST(MM8ChestBulk, TargetedTelekinesisSpringsNativeTrapThenOpensWithoutTakingLoot) {
    chest_bulk::createCaster(game);
    chest_bulk::prepareTelekinesis();
    chest_bulk::travel(game, "d05.blv");
    ASSERT_TRUE(vChests[kTempleChest].Trapped());
    const auto owned = chest_bulk::pack(*pParty);
    const auto gold = pParty->GetGold();
    const int mana = pParty->pCharacters[0].mana;
    auto trapTape = tapes.custom([] { return trapSprites(); });
    auto hp = charTapes.hp(0);
    auto speech = tapes.speeches();
    test.startTaping();
    game.tick();
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME); // Failing native disarm springs the trap; it does not open the UI.
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20); // Owned executable spell42 table, all four masteries.
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_LT(hp.min(), hp.front()); // This close target is within the native trap radius; no remote immunity claim.
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    const auto sprung = chest_bulk::bytes(chest_bulk::wire(kTempleChest));
    waitForTrapEffect(game);
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 40);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_MISSES(speech.flatten(), SPEECH_TRAP_DISARMED);
    chest_bulk::close(game);
}

GAME_TEST(MM8ChestBulk, TargetedTelekinesisUsesSelectedDisarmAndClearsItsSpeechFlag) {
    chest_bulk::createCaster(game);
    chest_bulk::prepareTelekinesis();
    // Native success threshold for original d05 lock1; the spell's rank is not a replacement disarm score.
    pParty->pCharacters.rosterAt(7).setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(2, MASTERY_NOVICE));
    chest_bulk::travel(game, "d05.blv");
    auto traps = tapes.custom([] { return trapSprites(); });
    auto hp = charTapes.hp(0);
    auto speech = tapes.speeches();
    const auto owned = chest_bulk::pack(*pParty);
    const auto gold = pParty->GetGold();
    const int mana = pParty->pCharacters[0].mana;
    test.startTaping();
    game.tick();
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_FALSE(vChests[kTempleChest].Trapped());
    EXPECT_EQ(traps, tape(0));
    EXPECT_EQ(hp.size(), 1);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_MISSES(speech.flatten(), SPEECH_TRAP_DISARMED);
    EXPECT_FALSE(OpenedTelekinesis); // Native transient flag ends at this event, never a persistent disarm modifier.
}
