#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"

#include "Engine/Random/Random.h"
#include "GUI/MM8HudLayout.h"
#include "Utility/ScopeGuard.h"

namespace {

namespace owner = mm8_owner_test;
constexpr ItemId markerId = static_cast<ItemId>(618); // Native Power Stone in the island's first chest.
using InventoryState = std::map<int, std::string>;

InventoryState inventoryState(const Character &character) {
    InventoryState result;
    for (auto entry : character.inventory.entries()) {
        const auto rect = entry.geometry();
        result[entry.index()] = fmt::format("{}:{}:{}:{}:{}:{}:", std::to_underlying(entry.zone()),
            rect.x, rect.y, rect.w, rect.h, std::to_underlying(entry.slot())) + chest_bulk::bytes(chest_bulk::raw(*entry));
    }
    return result;
}

void prepareMembers(EngineController &game) {
    game.runGameRoutine([] {
        // Declared retained native bodies; recruitment and natural recovery acquisition are not claimed.
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 12, 28, 49});
        for (int slot = 0; slot < 5; ++slot) {
            Character &member = pParty->pCharacters[slot];
            member.conditions.resetAll();
            member.health = member.GetMaxHealth();
            member.timeToRecovery = 0_ticks;
            member.inventory.clear(); // Explicit capacity and ownership fixture.
            GameUI_ReloadPlayerPortraits(slot, member.uCurrentFace);
        }
        pParty->setActiveCharacterIndex(0);
    });
}

void seedChest(const Item &marker) {
    ASSERT_EQ(marker.itemId, markerId);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    vChests[0].inventory.clear();
    vChests[0].inventory.add(marker);
    vChests[0].flags &= ~CHEST_TRAPPED; // Isolate selection and transfer, not disarm or trap damage.
}

void clickPortrait(EngineController &game, int slot) {
    // Real HUD pixel input. This never calls GameUI_OnPlayerPortraitLeftClick directly.
    game.pressAndReleaseButton(BUTTON_LEFT, mm8HudPortraitPosition(slot) + Pointi(31, 40));
    game.tick();
}

void takeMarkerAndCheckAllOwners(EngineController &game, int recipient) {
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    std::vector<InventoryState> before;
    for (const Character &member : pParty->pCharacters)
        before.push_back(inventoryState(member));
    const auto inactiveBefore = inventoryState(pParty->pCharacters.rosterAt(2));
    const auto markerBytes = chest_bulk::bytes(chest_bulk::raw(*vChests[0].inventory.find(markerId)));
    auto expectedChest = chest_bulk::wire(0);
    const int record = vChests[0].inventory.find(markerId).index();
    chest_bulk::erase(&expectedChest, record);
    const int goldBefore = pParty->GetGold();

    // Existing port convenience input, not a claim that original MM8 implemented Ctrl+Space.
    ASSERT_NO_FATAL_FAILURE(chest_bulk::takeAll(game));
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chest_bulk::bytes(expectedChest));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->GetGold(), goldBefore);
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        if (slot != recipient) {
            EXPECT_EQ(inventoryState(pParty->pCharacters[slot]), before[slot]);
        } else {
            ASSERT_TRUE(before[slot].empty());
            const auto after = chest_bulk::pack(*pParty, slot);
            EXPECT_EQ(after, std::vector<std::string>{markerBytes});
        }
    }
    EXPECT_EQ(inventoryState(pParty->pCharacters.rosterAt(2)), inactiveBefore);
}

} // namespace

GAME_TEST(MM8ChestInactiveRecipients, ChestScreenRecoveringSelectionAndLootOwnershipWithExplicitPortOffAndNativeBaselines) {
    const bool original = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(original));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    ASSERT_NO_FATAL_FAILURE(prepareMembers(game));
    ASSERT_NO_FATAL_FAILURE(chest_bulk::openIsland(game));
    ASSERT_TRUE(vChests[0].inventory.find(markerId));
    const Item marker = *vChests[0].inventory.find(markerId);
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));

    // Official S22 removes the chest-screen recovery gate unconditionally. This test proposes the existing MM8
    // port flag as a comparison policy; false is NOT an emulated original GrayFace S22 INI switch. SCREEN_GAME
    // recovering selection is adjacent O8 behavior and cannot substitute for the SCREEN_CHEST positive below.
    // A sleeping, zero-recovery body is a native baseline: do not introduce a CanAct guard absent from that branch.
    for (bool fixed : {false, true}) {
        for (int state = 0; state < 3; ++state) { // ready, recovering-and-CanAct, sleeping-with-zero-recovery.
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(state);
            engine->config->gameplay.FixMM8InactivePlayersActing.setValue(fixed);
            ASSERT_NO_FATAL_FAILURE(prepareMembers(game));
            ASSERT_NO_FATAL_FAILURE(seedChest(marker));
            ASSERT_NO_FATAL_FAILURE(chest_bulk::openIsland(game)); // A opens through the original authored face.
            ASSERT_EQ(current_screen_type, SCREEN_CHEST);
            ASSERT_EQ(pParty->activeCharacterIndex(), 0);
            Character &second = pParty->pCharacters[1];
            second.timeToRecovery = state == 1 ? 60000_ticks : 0_ticks;
            if (state == 2)
                second.conditions.set(CONDITION_SLEEP, pParty->playing_time);
            ASSERT_EQ(second.CanAct(), state != 2);
            const auto recovery = second.timeToRecovery;
            const auto chestBefore = chest_bulk::bytes(chest_bulk::wire(0));
            ASSERT_NO_FATAL_FAILURE(clickPortrait(game, 1));
            ASSERT_EQ(current_screen_type, SCREEN_CHEST); // Different member: no character-record toggle.
            const int expected = state == 1 && !fixed ? 0 : 1;
            EXPECT_EQ(pParty->activeCharacterIndex(), expected);
            EXPECT_EQ(second.timeToRecovery, recovery); // Selection cannot grant an attack or shorten recovery.
            EXPECT_EQ(second.conditions.has(CONDITION_SLEEP), state == 2);
            EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chestBefore);
            ASSERT_NO_FATAL_FAILURE(takeMarkerAndCheckAllOwners(game, expected));

            // A same-owner chest portrait keeps the native inventory toggle. Do not repeat SCREEN_GAME digits,
            // which would open CharacterUI and prevent a later world-face click from dispatching.
            ASSERT_NO_FATAL_FAILURE(clickPortrait(game, pParty->activeCharacterIndex()));
            EXPECT_EQ(current_screen_type, SCREEN_CHEST_INVENTORY);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            ASSERT_EQ(current_screen_type, SCREEN_CHEST);
            ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
        }
    }
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("chest_screen_selection_rows", 6);
    testing::Test::RecordProperty("recovering_positive_rows", 1);
    testing::Test::RecordProperty("sleeping_zero_recovery_native_controls", 2);
}

GAME_TEST(MM8ChestInactiveRecipients, NoSelectedOpenChestContactComposesEventStandInAndRestoresHudWithNativeOffControl) {
    const bool oldEvents = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldSelection = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldEvents);
        engine->config->gameplay.FixMM8InactivePlayersActing.setValue(oldSelection));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    ASSERT_NO_FATAL_FAILURE(prepareMembers(game));
    ASSERT_NO_FATAL_FAILURE(chest_bulk::openIsland(game));
    ASSERT_TRUE(vChests[0].inventory.find(markerId));
    const Item marker = *vChests[0].inventory.find(markerId);
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);

    // Separate O2/EVT composition probe, NOT S22 credit. The official inactive-event hook temporarily writes the
    // actual active-member global for the synchronous event, then restores zero. Native/off OpenChest refuses
    // zero active. Port virtual `_activeStandIn` currently does not reach Chest::open. This untrapped declared
    // fixture isolates that admission/lifetime gap; it supplies no trap/disarm or terminal-party eligibility proof.
    // No direct runEvent/Chest::open call stands in for input: pressureInput uses real forward-wall contact on a
    // declared solid/pressure-sensitive original event face, preserving the ordinary no-selected click refusal.
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(prepareMembers(game));
        ASSERT_NO_FATAL_FAILURE(seedChest(marker));
        for (int slot = 0; slot < 5; ++slot) {
            Character &member = pParty->pCharacters[slot];
            member.timeToRecovery = 60000_ticks;
            if (slot != 1)
                member.conditions.set(CONDITION_SLEEP, pParty->playing_time);
            ASSERT_EQ(member.CanAct(), slot == 1); // Current port's declared event-candidate predicate.
        }
        pParty->setActiveCharacterIndex(-1);
        std::vector<InventoryState> before;
        for (const Character &member : pParty->pCharacters)
            before.push_back(inventoryState(member));
        const auto inactiveBefore = inventoryState(pParty->pCharacters.rosterAt(2));
        const auto chestBefore = chest_bulk::bytes(chest_bulk::wire(0));
        const int goldBefore = pParty->GetGold();
        owner::LocalProgram program(game, owner::record(501, 0, EVENT_OpenChest, {0}) + owner::exit(501, 1));
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game));
        EXPECT_EQ(chestWindow(), fixed ? 0 : -1);
        EXPECT_EQ(current_screen_type, fixed ? SCREEN_CHEST : SCREEN_GAME);
        EXPECT_FALSE(pParty->hasActiveCharacter()); // Synchronous event does not leave a permanent HUD selection.
        EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chestBefore);
        EXPECT_EQ(pParty->GetGold(), goldBefore);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        for (int slot = 0; slot < 5; ++slot)
            EXPECT_EQ(inventoryState(pParty->pCharacters[slot]), before[slot]);
        EXPECT_EQ(inventoryState(pParty->pCharacters.rosterAt(2)), inactiveBefore);
        if (chestWindow() == 0) {
            // Once the event has returned and restored HUD zero, ordinary chest input chooses a recipient.
            // This exercises S22-dependent composition without relabeling the admission gap as S22 itself.
            ASSERT_NO_FATAL_FAILURE(clickPortrait(game, 1));
            EXPECT_EQ(pParty->activeCharacterIndex(), 1);
            ASSERT_NO_FATAL_FAILURE(takeMarkerAndCheckAllOwners(game, 1));
            ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
        }
    }
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("no_selected_open_chest_contact_rows", 2);
    testing::Test::RecordProperty("predicate_scope", "O2_EVT_OpenChest_composition_not_S22");
}


namespace {

class OwnOperandDraws final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi == 5 ? 3 : 0; }
    int peek(int hi) const override { return hi == 5 ? 3 : 0; }
    void seed(int) override {}
};

void prepareOwnDamageMembers(EngineController &game, bool fifthCanAct) {
    ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, false));
    for (int slot = 0; slot < 5; ++slot) {
        Character &member = pParty->pCharacters[slot];
        owner::clearBaseResistanceFixture(member); // No equipment or buffs can block the script's Sleep.
        member.health = 1000;
        if (!fifthCanAct || slot != 4)
            member.conditions.set(CONDITION_SLEEP, pParty->playing_time);
        ASSERT_EQ(member.CanAct(), fifthCanAct && slot == 4);
    }
    ASSERT_FALSE(pParty->hasActiveCharacter());
}

} // namespace

GAME_TEST(MM8ChestInactiveRecipients, EntryStandInSurvivesActualPartySleepBeforeOwnActiveDamageWithNativeOffControl) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const auto oldMarker = engine->_persistentVariables.mapVars[74];
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix);
        engine->config->debug.NoDamage.setValue(oldDamage); engine->_persistentVariables.mapVars[74] = oldMarker);
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    engine->config->debug.NoDamage.setValue(false);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(prepareOwnDamageMembers(game, true));
        engine->_persistentVariables.mapVars[74] = 0;
        // Authoritative MM8 operand0x6D: raw-2 maps to VAR_Asleep0x6B. Independent native Set dispatcher
        // 0x448D4B handles raw0x6B..0x7B by subtracting0x6B and calling SetCondition; 0x6D is condition2 Sleep.
        // The fifth body is the sole candidate AT ENTRY. The actual Set script then puts all five to sleep before
        // the first own-active consumer. This guards existing eager MM8 execute-entry selection, not a new defect.
        owner::LocalProgram program(game, owner::record(501, 0, EVENT_ForPartyMember, {5}) +
            owner::variable(501, 1, EVENT_Set, 0x6D, 1) +
            owner::record(501, 2, EVENT_ReceiveDamage, {7, static_cast<int>(DAMAGE_ENERGY), 64, 0, 0, 0}) +
            owner::record(501, 3, EVENT_ForPartyMember, {4}) +
            owner::variable(501, 4, EVENT_Compare, 0x6D, 1, 7) +
            owner::variable(501, 5, EVENT_Set, 0xC7, 22) + owner::exit(501, 6) +
            owner::variable(501, 7, EVENT_Set, 0xC7, 11) + owner::exit(501, 8));
        OwnOperandDraws draws; // A fresh random fallback would choose fourth, not the entry-selected fifth.
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &draws;
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game));
        // Compare/branch ran synchronously before normal per-frame maybeWakeSoloSurvivor could wake a body.
        // Off may legitimately auto-wake first afterwards; neither post-frame HUD nor Sleep normalization is a
        // damage witness. The branch marker proves the fifth body's Sleep state immediately after the opcode.
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], fixed ? 22 : 11);
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(slot);
            const bool hit = fixed && slot == 4;
            EXPECT_EQ(pParty->pCharacters[slot].health, hit ? 936 : 1000);
            EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT], 20);
            EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_INTELLIGENCE], 20);
        }
        EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_MIGHT], 77);
        EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_INTELLIGENCE], 88);
    }
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("entry_candidate_then_script_sleep_rows", 2);
    testing::Test::RecordProperty("predicate_scope", "existing_eager_O2_regression_not_new_requirement_credit");
}

GAME_TEST(MM8ChestInactiveRecipients, RetiredFifthStandInRefusesChestWithoutReselectingAndStopsTheFollowingMarker) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const auto oldMarker = engine->_persistentVariables.mapVars[74];
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix);
        engine->_persistentVariables.mapVars[74] = oldMarker);
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    ASSERT_NO_FATAL_FAILURE(prepareMembers(game));
    ASSERT_NO_FATAL_FAILURE(chest_bulk::openIsland(game));
    ASSERT_TRUE(vChests[0].inventory.find(markerId));
    const Item marker = *vChests[0].inventory.find(markerId);
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));

    // Explicit bounded port policy, NOT a claim about original/GF retired-owner semantics. The entry-selected
    // fifth occupied position ceases to exist after actual event dismissal; OpenChest must refuse rather than
    // assert, access an unoccupied body, reselect, or borrow the first body's variable recipient.
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(prepareOwnDamageMembers(game, true));
        ASSERT_NO_FATAL_FAILURE(seedChest(marker));
        // Declared nonempty inventory canaries: each occupied owner has a distinct count of the same native
        // physical item. In particular, retired roster49 must retain its five copies after membership changes.
        for (int slot = 0; slot < 5; ++slot)
            for (int count = 0; count <= slot; ++count)
                ASSERT_TRUE(pParty->pCharacters[slot].inventory.tryAdd(marker));
        ASSERT_EQ(pParty->pCharacters.size(), 5);
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 49);
        ASSERT_FALSE(pParty->hasActiveCharacter());
        std::vector<InventoryState> rosterBefore;
        for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
            rosterBefore.push_back(inventoryState(pParty->pCharacters.rosterAt(roster)));
        const auto chestBefore = chest_bulk::bytes(chest_bulk::wire(0));
        const int goldBefore = pParty->GetGold();
        engine->_persistentVariables.mapVars[74] = 0;

        // MM8 raw Players variable0x13E maps to VAR_MM8_Players. Native Subtract consumes an occupied slot,
        // here zero-based4, through the ordinary event membership path. ForPartyMember0 deliberately carries
        // the map-marker feedback on a surviving body and must NOT replace OpenChest's cached own-active owner.
        owner::LocalProgram program(game, owner::record(501, 0, EVENT_ForPartyMember, {0}) +
            owner::variable(501, 1, EVENT_Subtract, 0x13E, 4) +
            owner::variable(501, 2, EVENT_Set, 0xC7, 41) +
            owner::record(501, 3, EVENT_OpenChest, {0}) +
            owner::variable(501, 4, EVENT_Set, 0xC7, 99) + owner::exit(501, 5));
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game)); // Actual contact and exactly one execution revision.
        ASSERT_EQ(pParty->pCharacters.size(), 4);
        constexpr std::array<size_t, 4> remaining = {0, 7, 12, 28};
        for (size_t slot = 0; slot < remaining.size(); ++slot)
            EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), remaining[slot]);
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(49));
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 41); // Reached chest, but did not run its successor99.
        EXPECT_EQ(chestWindow(), -1);
        EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chestBefore);
        EXPECT_EQ(pParty->GetGold(), goldBefore);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_EQ(pParty->pCharacters.rosterSize(), rosterBefore.size());
        for (size_t roster = 0; roster < rosterBefore.size(); ++roster)
            EXPECT_EQ(inventoryState(pParty->pCharacters.rosterAt(roster)), rosterBefore[roster]) << roster;
        // Removing the only awake member may cause ordinary post-event auto-wake/focus normalization. Neither
        // post-frame Sleep nor HUD selection is an oracle for this synchronous occupied-range refusal.
    }
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("retired_cached_fifth_actual_contact_rows", 2);
    testing::Test::RecordProperty("predicate_scope", "explicit_bounded_port_refusal_not_native_retirement_parity");
}
