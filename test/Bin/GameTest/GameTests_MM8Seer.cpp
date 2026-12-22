#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8SeerTestHelpers.h"

#include "Engine/Party.h"
#include "Engine/mm7_data.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/MapTable.h"
#include "Library/Logger/Logger.h"

static constexpr ItemId questItem = static_cast<ItemId>(617);
static constexpr HouseId questHouse = static_cast<HouseId>(173);
static constexpr int questGiver = 1;

GAME_TEST(MM8Seer, ReturnsALostQuestItemOnce) {
    // The Seer gives a lost quest item back, and a party that holds it again gets no second copy.
    createClassProfileHero(game);
    seer_test::visitSeer(game); // Ravenshore's first-arrival script clears the delivery's quest bit.
    pack_test::enterOutdoorHouse(game, "out01.odm", questHouse);
    journey_test::resident(game, questGiver);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2); // The second press hands the quest item over.
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(212)]);
    seer_test::pickUp(game, questItem);
    seer_test::throwHeldIntoTheSea(game);
    ASSERT_EQ(seer_test::carriedCopies(questItem), 0);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(questItem); });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Back to the topics, which pockets the held item.
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_CONTAINS(text, seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL, questItem, ITEM_NULL));
    EXPECT_EQ(copies, tape(0, 1));
}

static std::string probeLost() {
    // TEMP probe.
    std::string maps;
    for (const auto &[name, bytes] : pMapDeltas)
        maps += " " + name;
    return fmt::format("seer lost {} parked{}", std::to_underlying(mm8::seerLostArtifact(*pParty).value_or(ITEM_NULL)), maps);
}

static std::string probeArtifact(ItemId id) {
    // TEMP probe.
    const int index = mm8::artifactCollectionIndex(id);
    std::string where;
    for (size_t i = 0; i < pParty->pCharacters.rosterSize(); ++i)
        if (pParty->pCharacters.rosterAt(i).inventory.find(id))
            where += fmt::format(" roster{}", i);
    if (pParty->pPickedItem.itemId == id)
        where += " cursor";
    for (const MM8ItemRecord &item : pParty->mm8Storage)
        if (item.rawDword(MM8ItemDword::NUMBER) == std::to_underlying(id))
            where += " storage";
    for (HouseId house : pParty->standartItemsInShops.indices())
        for (size_t i = 0; i < 12; ++i)
            if (pParty->standartItemsInShops[house][i].itemId == id || pParty->specialItemsInShops[house][i].itemId == id)
                where += fmt::format(" shop{}", std::to_underlying(house));
    for (size_t i = 0; i < pSpriteObjects.size(); ++i) {
        const SpriteObject &sprite = pSpriteObjects[i];
        if (sprite.containing_item.itemId == id)
            where += fmt::format(" sprite{}(desc{} at {},{},{} v{},{},{} attr{:x})", i, sprite.uObjectDescID,
                static_cast<int>(sprite.vPosition.x), static_cast<int>(sprite.vPosition.y), static_cast<int>(sprite.vPosition.z),
                static_cast<int>(sprite.vVelocity.x), static_cast<int>(sprite.vVelocity.y), static_cast<int>(sprite.vVelocity.z),
                std::to_underlying(sprite.uAttributes));
    }
    for (size_t i = 0; i < vChests.size(); ++i)
        for (InventoryConstEntry entry : vChests[i].inventory.entries())
            if (entry->itemId == id)
                where += fmt::format(" chest{}[{} zone{}]", i, entry.index(), static_cast<int>(entry.zone()));
    for (size_t i = 0; i < pActors.size(); ++i) {
        const Actor &actor = pActors[i];
        const bool carries = std::ranges::any_of(actor.items, [id](const Item &item) { return item.itemId == id; });
        if (actor.carriedItemId == id || carries)
            where += fmt::format(" actor{}(state{} at {},{},{})", i, static_cast<int>(actor.aiState),
                static_cast<int>(actor.pos.x), static_cast<int>(actor.pos.y), static_cast<int>(actor.pos.z));
    }
    return fmt::format("{} generated{} held{} sold{}:{}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
        pParty->mm8GeneratedArtifacts[index], pParty->mm8ArtifactRecovery.held[index], pParty->mm8ArtifactRecovery.sold[index],
        where);
}

GAME_TEST(MM8Seer, TempProbeArtifact530) {
    // TEMP probe: where artifact 530 is made and where it goes along ReturnsALostQuestItemOnce's route.
    constexpr ItemId probed = static_cast<ItemId>(530);
    createClassProfileHero(game);
    auto where = tapes.custom([] { return probeArtifact(probed); });
    test.startTaping();
    MM_INFO("probe step new game: {} | {}", probeArtifact(probed), probeLost());
    seer_test::visitSeer(game);
    MM_INFO("probe step first Seer visit: {} | {}", probeArtifact(probed), probeLost());
    pack_test::enterOutdoorHouse(game, "out01.odm", questHouse);
    MM_INFO("probe step back on out01: {} | {}", probeArtifact(probed), probeLost());
    journey_test::resident(game, questGiver);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    seer_test::pickUp(game, questItem);
    MM_INFO("probe step quest item picked up: {} | {}", probeArtifact(probed), probeLost());
    seer_test::throwHeldIntoTheSea(game);
    MM_INFO("probe step quest item at sea: {} | {}", probeArtifact(probed), probeLost());
    seer_test::visitSeer(game);
    MM_INFO("probe step second Seer visit: {} | {}", probeArtifact(probed), probeLost());
    seer_test::askSeer(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    MM_INFO("probe step quest item pocketed: {} | {}", probeArtifact(probed), probeLost());
    seer_test::askSeer(game);
    MM_INFO("probe step last ask: {} held {}", probeArtifact(probed), std::to_underlying(pParty->pPickedItem.itemId));
    test.stopTaping();
    for (const std::string &line : where)
        MM_INFO("probe frame: {}", line);
    ADD_FAILURE() << "TEMP probe, read the probe lines above";
}

GAME_TEST(MM8Seer, ReturnsAnArtifactLostAtSea) {
    // An artifact that a loot roll made and that the party then threw into the sea comes back from the Seer.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());
    seer_test::pickUp(game, seer_test::artifact);
    seer_test::throwHeldIntoTheSea(game);
    ASSERT_EQ(seer_test::carriedCopies(seer_test::artifact), 0);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(seer_test::artifact); });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL, seer_test::artifact));
    EXPECT_EQ(copies, tape(0, 1));
}

GAME_TEST(MM8Seer, KeepsAnArtifactLeftOnAnotherMap) {
    // An artifact lying on the ground of a map the party left is not lost, so the Seer doesn't make another one.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());
    seer_test::pickUp(game, seer_test::artifact);
    seer_test::throwHeldOntoOpenGround(game);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(seer_test::carriedCopies(seer_test::artifact), 0);
}

GAME_TEST(MM8Seer, KeepsASoldArtifact) {
    // An artifact sold to a shop never comes back from the Seer, so selling it and asking again can't make gold.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());

    auto gold = tapes.gold();
    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(seer_test::artifact); });
    test.startTaping();
    seer_test::sellArtifact(game);
    seer_test::visitSeer(game);
    seer_test::askSeer(game);
    test.stopTaping();
    ASSERT_EQ(gold.size(), 2);
    EXPECT_GT(gold.back(), gold.front());
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_MISSES(text, seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(copies, tape(1, 0));
}
