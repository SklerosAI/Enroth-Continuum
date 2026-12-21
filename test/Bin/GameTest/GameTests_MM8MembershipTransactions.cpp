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
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Spells/Spells.h"
#include "Utility/Math/TrigLut.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UISpell.h"
#include "Io/Mouse.h"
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
    int result = pParty->pPickedItem.itemId != ITEM_NULL && pParty->pPickedItem.mm8RawRecord &&
        pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING) == tag;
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

static void mm8TransactionClickInnDoor(EngineController &game) {
    for (size_t face = 0; face < pOutdoor->faces.size(); ++face) {
        const auto &surface = pOutdoor->faces[face];
        if (!surface.Clickable() || !engine->_localEventMap.isInteractive(surface.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(surface.eventId), [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == static_cast<HouseId>(185);
            }))
            continue;
        try {
            game.pointMouseAtFace(face);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        } catch (const Exception &) {
            continue;
        }
        if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse &&
            window_SpeakInHouse->houseId() == static_cast<HouseId>(185))
            return;
    }
    FAIL() << "No visible original Inn door accepts the current physical ray";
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
                // Potion recovery can leave no ready selection. Dismissal starts from a new actual portrait selection.
                game.pressGuiButton(fmt::format("Game_Character{}", slot + 1));
                game.tick();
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

static std::vector<Duration> mm8TransactionRecoveries() {
    std::vector<Duration> result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back(body.timeToRecovery);
    return result;
}

static std::vector<int> mm8TransactionHealth() {
    std::vector<int> result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back(body.health);
    return result;
}

static std::vector<int> mm8TransactionMana() {
    std::vector<int> result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back(body.mana);
    return result;
}

GAME_TEST(MM8MembershipTransactions, RealDismissAndRehireRemapRecoveryAndPreparedCastRecipientsAcrossEveryRemovablePosition) {
    // A prepared cast must follow retained caster/target identities through the real two-click Inn transaction.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    const bool oldSelection = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(oldSelection));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (int count = 2; count <= 5; ++count) {
        for (int removed = 1; removed < count; ++removed) {
            for (int role = -1; role < 4; ++role) {
                SCOPED_TRACE(fmt::format("occupied={} removed={} queued-role={}", count, removed, role));
                ASSERT_NO_FATAL_FAILURE(mm8TransactionFixture(game, count));
                std::vector<int> survivors;
                for (int offset = 1; offset < count; ++offset)
                    survivors.push_back((removed + offset) % count);
                ASSERT_FALSE(survivors.empty());
                const int casterSlot = role == 1 || role == 3 ? removed : survivors[0];
                const int targetSlot = role == 2 || role == 3 ? removed : survivors[survivors.size() > 1 ? 1 : 0];
                ASSERT_EQ(casterSlot == removed, role == 1 || role == 3);
                ASSERT_EQ(targetSlot == removed, role == 2 || role == 3);
                SCOPED_TRACE(fmt::format("caster-slot={} target-slot={}", casterSlot, targetSlot));
                const size_t caster = mm8TransactionOrder[casterSlot];
                const size_t target = mm8TransactionOrder[targetSlot];
                for (int slot = 0; slot < count; ++slot) {
                    auto &body = pParty->pCharacters[slot];
                    body.health = 1;
                    body.timeToRecovery = Duration::fromTicks(slot ? 1000 + slot * 100 : 0);
                    pParty->pTurnBasedCharacterRecoveryTimes[slot] = Duration::fromTicks(11 + slot);
                }
                auto &reader = pParty->pCharacters.rosterAt(caster);
                reader.classType = CLASS_MM8_CLERIC;
                reader.mm8ClassForm.reset();
                reader.setSkillValue(SKILL_BODY, CombinedSkillValue(5, MASTERY_NOVICE));
                reader.setSpellKnown(SPELL_BODY_FIRST_AID);
                reader.mana = 100;
                reader.timeToRecovery = 0_ticks;
                game.pressGuiButton(fmt::format("Game_Character{}", removed + 1));
                game.tick();
                ASSERT_EQ(mm8TransactionSelected(), static_cast<int>(mm8TransactionOrder[removed]));
                game.pressGuiButton("MM8Inn_Dismiss");
                game.tick();
                const auto beforeRecovery = mm8TransactionRecoveries();
                const auto beforeHealth = mm8TransactionHealth();
                const auto beforeMana = mm8TransactionMana();
                auto expectedSlotRecovery = pParty->pTurnBasedCharacterRecoveryTimes;
                for (int slot = removed; slot < count - 1; ++slot)
                    expectedSlotRecovery[slot] = expectedSlotRecovery[slot + 1];
                expectedSlotRecovery[count - 1] = 0_ticks;
                auto order = tapes.custom(&mm8TransactionOrderNow);
                auto selected = tapes.custom(&mm8TransactionSelected);
                auto health = tapes.custom(&mm8TransactionHealth);
                auto mana = tapes.custom(&mm8TransactionMana);
                auto items = tapes.custom(&mm8TransactionItems);
                test.startTaping();
                game.tick();
                if (role >= 0) {
                    // Already-confirmed queue fields are a component fixture, separate from target-picker input.
                    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_BODY_FIRST_AID, casterSlot, {}, {}));
                    ASSERT_TRUE(pGUIWindow_CastTargetedSpell);
                    auto *queued = pGUIWindow_CastTargetedSpell->spellInfo();
                    queued->flags &= ~ON_CAST_CastingInProgress;
                    queued->targetPid = Pid();
                    queued->targetCharacterIndex = targetSlot;
                    pGUIWindow_CastTargetedSpell = nullptr;
                    mouse->SetCursorImage("MICON1");
                    ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                }
                game.pressGuiButton("MM8Inn_Dismiss");
                game.tick();
                std::vector<size_t> expected(mm8TransactionOrder.begin(), mm8TransactionOrder.begin() + count);
                expected.erase(expected.begin() + removed);
                EXPECT_EQ(order.frontBack(), tape(std::vector<size_t>(mm8TransactionOrder.begin(), mm8TransactionOrder.begin() + count), expected));
                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes, expectedSlotRecovery);
                EXPECT_EQ(items, tape(items.front()));
                EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                auto expectedHealth = beforeHealth;
                auto expectedMana = beforeMana;
                const bool committed = role == 0;
                if (committed) {
                    expectedHealth[target] += 15;
                    expectedMana[caster] -= pSpellDatas[SPELL_BODY_FIRST_AID].mana_per_skill[MASTERY_NOVICE];
                    EXPECT_GT(reader.timeToRecovery, 0_ticks);
                }
                EXPECT_EQ(health.frontBack(), tape(beforeHealth, expectedHealth));
                EXPECT_EQ(mana.frontBack(), tape(beforeMana, expectedMana));
                auto expectedRecovery = beforeRecovery;
                if (committed)
                    expectedRecovery[caster] = reader.timeToRecovery;
                EXPECT_EQ(mm8TransactionRecoveries(), expectedRecovery);
                if (role == -1)
                    EXPECT_EQ(selected.back(), 0);
                if (pParty->hasActiveCharacter())
                    EXPECT_TRUE(std::ranges::contains(expected, static_cast<size_t>(mm8TransactionSelected())));
                test.stopTaping();
                const size_t retainedSelection = expected.back();
                game.pressGuiButton(fmt::format("Game_Character{}", expected.size()));
                game.tick();
                ASSERT_EQ(mm8TransactionSelected(), static_cast<int>(retainedSelection));
                const auto recoveryAtRehire = mm8TransactionRecoveries();
                ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game,
                    pParty->pCharacters.rosterAt(mm8TransactionOrder[removed]).name));
                game.pressGuiButton("MM8Inn_Hire");
                game.tick();
                expected.push_back(mm8TransactionOrder[removed]);
                EXPECT_EQ(mm8TransactionOrderNow(), expected);
                EXPECT_EQ(mm8TransactionSelected(), static_cast<int>(retainedSelection));
                EXPECT_EQ(mm8TransactionRecoveries(), recoveryAtRehire);
                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes, expectedSlotRecovery);
                EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            }
        }
    }
}

static std::vector<int> mm8TransactionTurnSlots() {
    std::vector<int> result;
    for (const auto &entry : pTurnEngine->pQueue)
        if (entry.uPackedID.type() == OBJECT_Character)
            result.push_back(entry.uPackedID.id());
    std::ranges::sort(result);
    return result;
}

static std::vector<int64_t> mm8TransactionTurnState() {
    std::vector<int64_t> result = {pParty->bTurnBasedModeOn, std::to_underlying(pTurnEngine->turn_stage),
        pTurnEngine->turns_count, pTurnEngine->turn_initiative, pTurnEngine->pending_actions,
        pTurnEngine->uActionPointsLeft, pTurnEngine->ai_turn_timer.ticks()};
    for (const auto &entry : pTurnEngine->pQueue)
        result.insert(result.end(), {std::to_underlying(entry.uPackedID.type()), entry.uPackedID.id(),
            entry.actor_initiative, entry.uActionLength.ticks(), std::to_underlying(entry.AI_action_type)});
    return result;
}

GAME_TEST(MM8MembershipTransactions, NativeTurnInputKeepsEachOccupiedQueueAndRefusedInnMembershipThenRebuildsAfterExit) {
    const bool oldTurnBasedHiring = engine->config->gameplay.FixMM8TurnBasedHiring.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TurnBasedHiring.setValue(oldTurnBasedHiring));
    engine->config->gameplay.FixMM8TurnBasedHiring.setValue(false);
    // Turn-based hire/dismiss refusals preserve the real input-created queue at every supported party size.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (int count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        ASSERT_NO_FATAL_FAILURE(mm8TransactionFixture(game, count));
        for (auto &actor : pActors)
            actor.aiState = Disabled; // Isolated native turn queue, no competing enemy decisions.
        game.goToGame();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_TRUE(pParty->bTurnBasedModeOn);
        std::vector<int> expectedSlots;
        for (int slot = 0; slot < count; ++slot)
            expectedSlots.push_back(slot);
        EXPECT_EQ(mm8TransactionTurnSlots(), expectedSlots);
        for (int frame = 0; frame < 100 && pTurnEngine->turn_stage != TE_ATTACK; ++frame)
            game.tick();
        ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
        ASSERT_NO_FATAL_FAILURE(mm8TransactionClickInnDoor(game));
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(185));
        ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, "Transaction standby"));
        auto queue = tapes.custom(&mm8TransactionTurnState);
        auto order = tapes.custom(&mm8TransactionOrderNow);
        auto items = tapes.custom(&mm8TransactionItems);
        auto recovery = tapes.custom(&mm8TransactionRecoveries);
        test.startTaping();
        game.tick();
        game.pressGuiButton("MM8Inn_Hire");
        game.tick();
        if (count > 1) {
            game.pressGuiButton("Game_Character2");
            game.tick();
            ASSERT_NO_FATAL_FAILURE(mm8TransactionDismiss(game));
        }
        EXPECT_EQ(queue, tape(queue.front()));
        EXPECT_EQ(order, tape(order.front()));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(recovery, tape(recovery.front()));
        EXPECT_EQ(mm8TransactionTurnSlots(), expectedSlots);
        test.stopTaping();
        game.goToGame();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        EXPECT_FALSE(pParty->bTurnBasedModeOn);
        EXPECT_TRUE(pTurnEngine->pQueue.empty());
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
        if (count > 1) {
            game.pressGuiButton("Game_Character2");
            game.tick();
            ASSERT_NO_FATAL_FAILURE(mm8TransactionDismiss(game));
        }
        game.goToGame();
        for (auto &body : pParty->pCharacters)
            body.timeToRecovery = 0_ticks;
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        if (count > 1)
            expectedSlots.pop_back();
        EXPECT_TRUE(pParty->bTurnBasedModeOn);
        EXPECT_EQ(mm8TransactionTurnSlots(), expectedSlots);
        for (int frame = 0; frame < 100 && pTurnEngine->turn_stage != TE_ATTACK; ++frame)
            game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_FALSE(pParty->bTurnBasedModeOn);
        EXPECT_TRUE(pTurnEngine->pQueue.empty());
    }
}

static std::vector<int64_t> mm8TransactionBeacons() {
    std::vector<int64_t> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        for (const auto &beacon : pParty->pCharacters.rosterAt(roster).vBeacons) {
            result.push_back(beacon.has_value());
            if (beacon)
                result.insert(result.end(), {beacon->uBeaconTime.ticks(), static_cast<int64_t>(beacon->_partyPos.x),
                    static_cast<int64_t>(beacon->_partyPos.y), static_cast<int64_t>(beacon->_partyPos.z),
                    beacon->_partyViewYaw, beacon->_partyViewPitch, std::to_underlying(beacon->mapId), beacon->unknown});
        }
    }
    return result;
}

static void mm8TransactionRecover(EngineController &game, size_t roster) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters.rosterAt(roster).timeToRecovery; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(roster).timeToRecovery, 0_ticks);
}

GAME_TEST(MM8MembershipTransactions, RealActorProjectileWaterWalkAndBeaconKeepNativeLifetimeRulesThroughDismissRehireAndReorder) {
    // Retained sources survive slot compaction. Native departing-caster Water Walk is retired rather than revived.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(mm8TransactionFixture(game, 5));
    const Vec3f door = pParty->pos;
    const int doorYaw = pParty->_viewYaw * 360 / 2048;
    const int doorPitch = pParty->_viewPitch * 360 / 2048;
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Disabled;
    auto &source = pParty->pCharacters.rosterAt(49);
    source.classType = CLASS_MM8_LICH;
    source.mm8ClassForm.reset();
    source.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    source.setSkillValue(SKILL_FIRE, CombinedSkillValue(5, MASTERY_NOVICE));
    source.setSpellKnown(SPELL_WATER_LLOYDS_BEACON);
    source.setSpellKnown(SPELL_WATER_WATER_WALK);
    source.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    source.mana = 1000; // Explicit spell/skill/class/funds prerequisite, not acquisition or resource progression.
    const Pid sourcePid = mm8::worldCharacterSource(pParty->pCharacters, 1);
    ASSERT_EQ(sourcePid, Pid(OBJECT_Character, 49));
    Item scroll;
    mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(381));
    pParty->setHoldingItem(scroll);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(1) + Pointi(31, 40));
    game.tick(2);
    int summon = -1;
    for (const auto &actor : pActors)
        if (actor.summonerId == sourcePid)
            summon = actor.id;
    ASSERT_GE(summon, 0);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(mm8TransactionRecover(game, 49));
    game.castSpell(1, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_SetTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot4");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(source.vBeacons[4]);
    const LloydBeacon beacon = *source.vBeacons[4];
    const auto beaconOwners = mm8TransactionBeacons();
    ASSERT_NO_FATAL_FAILURE(mm8TransactionRecover(game, 49));
    source.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_MASTER));
    game.castSpell(1, SPELL_WATER_WATER_WALK);
    game.tick();
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Active());
    ASSERT_EQ(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].caster, 49);
    ASSERT_NO_FATAL_FAILURE(mm8TransactionRecover(game, 49));
    game.teleportTo(engine->_currentLoadedMapId, door, doorYaw + 180, 0);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 1000, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    game.tick();
    game.castSpell(1, SPELL_FIRE_FIRE_BOLT);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const auto flightsNow = [sourcePid] {
        std::vector<int> result;
        for (size_t index = 0; index < pSpriteObjects.size(); ++index) {
            const auto &sprite = pSpriteObjects[index];
            if (sprite.uObjectDescID && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT && sprite.spell_caster_pid == sourcePid)
                result.push_back(index);
        }
        return result;
    };
    const auto flights = flightsNow();
    ASSERT_FALSE(flights.empty());
    game.teleportTo(engine->_currentLoadedMapId, door, doorYaw, doorPitch);
    ASSERT_NO_FATAL_FAILURE(mm8TransactionClickInnDoor(game));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(185));
    ASSERT_EQ(flightsNow(), flights);
    auto actorOwner = tapes.custom([summon] { return pActors[summon].summonerId; });
    auto projectileOwners = tapes.custom([flights] {
        std::vector<Pid> result;
        for (int index : flights)
            result.push_back(pSpriteObjects[index].spell_caster_pid);
        return result;
    });
    auto beacons = tapes.custom(&mm8TransactionBeacons);
    auto water = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Active(); });
    test.startTaping();
    game.tick();
    for (size_t departing : {size_t{49}, size_t{7}}) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(departing);
        ASSERT_TRUE(slot);
        game.pressGuiButton(fmt::format("Game_Character{}", *slot + 1));
        game.tick();
        ASSERT_NO_FATAL_FAILURE(mm8TransactionDismiss(game));
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(departing));
        EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, sourcePid), &source);
        EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, sourcePid).has_value(), departing != 49);
        ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, pParty->pCharacters.rosterAt(departing).name));
        game.pressGuiButton("MM8Inn_Hire");
        game.tick();
        ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(departing));
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(pParty->pCharacters.size() - 1), departing);
        EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, sourcePid), &source);
        EXPECT_EQ(flightsNow(), flights);
        EXPECT_EQ(source.vBeacons[4]->image, beacon.image);
    }
    EXPECT_EQ(mm8TransactionOrderNow(), (std::vector<size_t>{0, 12, 28, 49, 7}));
    EXPECT_EQ(actorOwner, tape(sourcePid));
    EXPECT_EQ(projectileOwners, tape(std::vector<Pid>(flights.size(), sourcePid)));
    EXPECT_EQ(beacons, tape(beaconOwners));
    EXPECT_EQ(water, tape(true, false));
    test.stopTaping();
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(mm8TransactionRecover(game, 49));
    source.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const int currentSlot = *pParty->pCharacters.activeIndexForRoster(49);
    game.castSpell(currentSlot, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_RecallTab");
    game.tick();
    EXPECT_EQ(mm8TransactionBeacons(), beaconOwners);
    EXPECT_EQ(source.vBeacons[4]->image, beacon.image);
    game.pressGuiButton("LloydsBook_Close");
    game.tick(2);
}
