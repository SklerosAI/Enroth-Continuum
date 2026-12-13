#include "Testing/Game/GameTest.h"
#include "MM8MissileDataTestHelpers.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8SessionHeader.h"

namespace md = missile_data_test;

namespace {
void expectSavedRadius(const MM8StagedSession &saved, int expected) {
    ASSERT_TRUE(saved.indoors());
    ASSERT_EQ(saved.header().mapName(), "d23.blv");
    ASSERT_NE(saved.indoorDelta(), nullptr);
    bool found = false;
    for (const auto &actor : saved.indoorDelta()->actors) {
        if (actor.monsterInfo.id < 157 || actor.monsterInfo.id > 159)
            continue;
        EXPECT_EQ(actor.radius, expected);
        found = true;
    }
    ASSERT_TRUE(found);
}
void expectRestoredRadius(int expected) {
    bool found = false;
    for (const Actor &actor : pActors) {
        if (std::to_underlying(actor.monsterInfo.id) < 157 || std::to_underlying(actor.monsterInfo.id) > 159)
            continue;
        EXPECT_EQ(actor.radius, expected);
        found = true;
    }
    ASSERT_TRUE(found);
}
void expectParkedTrash(EngineController &game) {
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto owned = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    EXPECT_EQ(md::trashEvent(), 284);
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
}
void expectSavedGear(const Party &party) {
    const auto &hero = party.pCharacters.rosterAt(0);
    for (const auto &[slot, tag] : {std::pair{ITEM_SLOT_OFF_HAND, 0xB1}, std::pair{ITEM_SLOT_ARMOUR, 0xB2}, std::pair{ITEM_SLOT_RING1, 0xB3}}) {
        const auto entry = hero.inventory.entry(slot);
        ASSERT_TRUE(entry);
        ASSERT_TRUE(entry->mm8RawRecord);
        EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING), tag);
        EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 13);
    }
    EXPECT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_SHIELD].Active());
    EXPECT_EQ(hero.pActiveSkills[SKILL_SHIELD].mastery(), MASTERY_GRANDMASTER);
}
} // namespace

GAME_TEST(MM8MissileDataProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(md::begin(game));
    ASSERT_NO_FATAL_FAILURE(md::mitigationGear(true, true, true, true));
    ASSERT_NO_FATAL_FAILURE(md::collectTrash(game, true)); // Preserve this actual native reward beside supplied gear.
    // Test teleports do not park the map. Ordinary Save captures the spent heap, and Load publishes that captured
    // map bank before relocating this fixture. A manual save alone does not replace the live parked-map cache.
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    {
        const auto heap = fortune_test::saved("save000.mm8");
        ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *heap));
    }
    ASSERT_EQ(md::trashEvent(), 284);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(md::arrow(game, 15));
    ASSERT_NO_FATAL_FAILURE(md::doorwayMap(game, true));
    ASSERT_NO_FATAL_FAILURE(md::chase(game, true));
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedRadius(*saved, 166));
    ASSERT_NO_FATAL_FAILURE(expectSavedGear(saved->party()));
    EXPECT_EQ(ore_test::ownedItems(saved->party()), owned);
}

GAME_TEST(MM8MissileDataProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    MM_AT_SCOPE_EXIT(md::policies(true, true));
    md::policies(false, false); // Explicit fresh process policy fixture, applied through the real resource loader.
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedRadius(*saved, 166)); // Raw durable owner is unchanged by selecting another policy.
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(expectSavedGear(*pParty));
    // Fresh restore preserves the captured actor owner verbatim. Ordinary map re-entry runs PrepareSprites.
    ASSERT_NO_FATAL_FAILURE(expectRestoredRadius(166));
    ASSERT_NO_FATAL_FAILURE(expectParkedTrash(game));
    ASSERT_NO_FATAL_FAILURE(md::arrow(game, 15)); // Same actual learned/functional owners after the file boundary.
    ASSERT_NO_FATAL_FAILURE(md::doorwayMap(game, false)); // Native re-entry derives radius175 from selected native data.
    ASSERT_NO_FATAL_FAILURE(md::chase(game, false));
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedRadius(*next, 175));
    EXPECT_EQ(ore_test::ownedItems(next->party()), owned);
}

GAME_TEST(MM8MissileDataProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    md::policies(true, true);
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedRadius(*saved, 175));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(expectSavedGear(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectRestoredRadius(175));
    ASSERT_NO_FATAL_FAILURE(expectParkedTrash(game));
    ASSERT_NO_FATAL_FAILURE(md::arrow(game, 15));
    ASSERT_NO_FATAL_FAILURE(md::doorwayMap(game, true));
    ASSERT_NO_FATAL_FAILURE(md::chase(game, true));
}
