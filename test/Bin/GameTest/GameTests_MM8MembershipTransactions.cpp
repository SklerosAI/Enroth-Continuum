#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"
#include "GUI/UI/UIPopup.h"
#include "Utility/ScopeGuard.h"

static constexpr std::array<size_t, 5> mm8TransactionOrder = {0, 49, 7, 12, 28};
static constexpr std::array mm8TransactionKeys = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2,
    PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4, PlatformKey::KEY_DIGIT_5};

static std::vector<size_t> mm8TransactionOrderNow() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

static int mm8TransactionSelected() {
    return pParty->hasActiveCharacter() ? static_cast<int>(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())) : -1;
}

static bool mm8TransactionButton(std::string_view name) {
    return std::ranges::any_of(window_SpeakInHouse->vButtons, [name](const GUIButton *button) { return button->id == name; });
}

static MM8ItemRecord mm8TransactionRaw(const Item &item) {
    return captureMM8WorldItem(item, engine->_mm8SessionResources->view().inventory);
}

static std::vector<std::string> mm8TransactionItems() {
    std::vector<std::string> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        for (const auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries()) {
            const auto cell = entry.geometry();
            const auto raw = mm8TransactionRaw(*entry);
            std::string key = fmt::format("{}:{}:{}:{}:{}:{}:{}:", roster, entry.index(), std::to_underlying(entry.slot()),
                cell.x, cell.y, cell.w, cell.h);
            const auto bytes = raw.bytes();
            key.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            result.push_back(std::move(key));
        }
    }
    return result;
}

static int mm8TransactionOwners(uint8_t tag) {
    int result = pParty->pPickedItem.mm8RawRecord && pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING) == tag;
    for (const auto &body : pParty->pCharacters.roster())
        for (const auto entry : body.inventory.entries())
            result += entry->mm8RawRecord && entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == tag;
    return result;
}

static void mm8TransactionFixture(EngineController &game, int count) {
    game.goToGame();
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    pack_test::setOrder(std::span(mm8TransactionOrder).first(count), 0);
    pParty->playerAlreadyPicked.fill(false);
    pParty->pTurnBasedCharacterRecoveryTimes.fill(0_ticks);
    for (auto &body : pParty->pCharacters.roster()) {
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
    }
    for (size_t roster : mm8TransactionOrder) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.inventory.clear();
        body.health = body.GetMaxHealth();
        body.mana = body.GetMaxMana();
        body.name = fmt::format("Retained transaction {}", roster);
    }
    for (int roster = 1; roster < 50; ++roster)
        pParty->_questBits.reset(static_cast<QuestBit>(400 + roster));
    for (size_t roster : mm8TransactionOrder)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
    pParty->_questBits.set(static_cast<QuestBit>(406));
    pParty->pCharacters.rosterAt(6).name = "Transaction standby";
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NE(dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get()), nullptr);
}

static void mm8TransactionDismiss(EngineController &game) {
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
}

GAME_TEST(MM8MembershipTransactions, EveryOccupiedAndEmptyPortraitAtEachPartySizeKeepsItsExactRetainedTransactionOwner) {
    // Every displayed portrait routes selection, cursor transfer and use to an occupied retained body only.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    const bool oldSelection = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(oldSelection));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (int count = 1; count <= 5; ++count) {
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(fmt::format("occupied={} portrait={}", count, slot));
            ASSERT_NO_FATAL_FAILURE(mm8TransactionFixture(game, count));
            const std::vector<size_t> expected(mm8TransactionOrder.begin(), mm8TransactionOrder.begin() + count);
            const uint8_t tag = 0xA0 + count * 5 + slot;
            Item item;
            mm8::setItemIdIntoNull(&item, static_cast<ItemId>(1), std::to_underlying(ITEM_IDENTIFIED));
            item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, tag);
            item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 91);
            item.maxCharges = 13;
            pParty->setHoldingItem(item); // Physical item and membership availability are declared prerequisites.
            const auto raw = mm8TransactionRaw(pParty->pPickedItem);
            for (int occupied = 0; occupied < count; ++occupied)
                pParty->pCharacters[occupied].timeToRecovery = Duration::fromTicks(1000 + occupied * 100);
            auto order = tapes.custom(&mm8TransactionOrderNow);
            auto selected = tapes.custom(&mm8TransactionSelected);
            auto cursor = tapes.custom([] { return mm8TransactionRaw(pParty->pPickedItem); });
            auto items = tapes.custom(&mm8TransactionItems);
            auto owners = tapes.custom([tag] { return mm8TransactionOwners(tag); });
            const Pointi portrait = mm8HudPortraitPosition(slot) + Pointi(31, 40);
            test.startTaping();
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, portrait);
            game.tick();
            EXPECT_EQ(order, tape(expected));
            EXPECT_EQ(owners, tape(1));
            if (slot < count) {
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                const auto bag = pParty->pCharacters[slot].inventory.find(static_cast<ItemId>(1));
                ASSERT_TRUE(bag);
                EXPECT_EQ(mm8TransactionRaw(*bag), raw);
                game.pressAndReleaseButton(BUTTON_LEFT, portrait);
                game.tick();
                EXPECT_EQ(selected.back(), static_cast<int>(expected[slot]));
                EXPECT_GT(pParty->pCharacters[slot].timeToRecovery, 0_ticks);
                EXPECT_EQ(mm8TransactionButton("MM8Inn_Dismiss"), slot > 0);
            } else {
                EXPECT_EQ(cursor, tape(raw));
                EXPECT_EQ(items, tape(items.front()));
                EXPECT_EQ(selected, tape(static_cast<int>(expected[0])));
            }
            game.pressAndReleaseKey(mm8TransactionKeys[slot]);
            game.tick();
            EXPECT_EQ(selected.back(), static_cast<int>(expected[slot < count ? slot : 0]));
            test.stopTaping();
            if (pParty->pPickedItem.itemId != ITEM_NULL)
                pParty->takeHoldingItem();
            for (int occupied = 0; occupied < count; ++occupied)
                pParty->pCharacters[occupied].health = 1;
            Item potion;
            mm8::setItemIdIntoNull(&potion, ITEM_POTION_CURE_WOUNDS, std::to_underlying(ITEM_IDENTIFIED));
            potion.potionPower = 5;
            pParty->setHoldingItem(potion);
            auto health = tapes.custom([] {
                std::vector<int> result;
                for (const auto &body : pParty->pCharacters)
                    result.push_back(body.health);
                return result;
            });
            auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
            test.startTaping();
            game.tick();
            game.pressAndReleaseButton(BUTTON_RIGHT, portrait);
            game.tick();
            auto expectedHealth = std::vector<int>(count, 1);
            if (slot < count)
                expectedHealth[slot] = 16;
            EXPECT_EQ(health.back(), expectedHealth);
            EXPECT_EQ(held.back(), slot < count ? ITEM_NULL : ITEM_POTION_CURE_WOUNDS);
            EXPECT_EQ(mm8TransactionOrderNow(), expected);
            test.stopTaping();
            if (pParty->pPickedItem.itemId != ITEM_NULL)
                pParty->takeHoldingItem();
            if (slot > 0 && slot < count) {
                ASSERT_EQ(mm8TransactionSelected(), static_cast<int>(expected[slot]));
                const auto before = mm8TransactionItems();
                mm8TransactionDismiss(game);
                auto without = expected;
                without.erase(without.begin() + slot);
                EXPECT_EQ(mm8TransactionOrderNow(), without);
                EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(expected[slot]));
                EXPECT_EQ(mm8TransactionItems(), before);
                ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, pParty->pCharacters.rosterAt(expected[slot]).name));
                game.pressGuiButton("MM8Inn_Hire");
                game.tick();
                without.push_back(expected[slot]);
                EXPECT_EQ(mm8TransactionOrderNow(), without);
                EXPECT_EQ(mm8TransactionItems(), before);
                EXPECT_EQ(mm8TransactionOwners(tag), 1);
            }
        }
        ASSERT_NO_FATAL_FAILURE(mm8TransactionFixture(game, count));
        const auto before = mm8TransactionOrderNow();
        ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, "Transaction standby"));
        game.pressGuiButton("MM8Inn_Hire");
        game.tick();
        auto expected = before;
        if (count < 5)
            expected.push_back(6);
        EXPECT_EQ(mm8TransactionOrderNow(), expected);
    }
}
