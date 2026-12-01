#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "Io/Mouse.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIPopup.h"

#include "Utility/Exception.h"

static void createProducerHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static std::string producerBytes(const MM8ItemRecord &record) {
    return {reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size()};
}

static void seedProducerNull(Item *item, int maximum, int padding) {
    // Explicit synthetic retained-owner fixture. Native persistent shelf Reset must retain these two bytes.
    MM8ItemRecord raw;
    raw.setRawDword(MM8ItemDword::ENCHANTMENT, 0xFEDCBA98);
    raw.setRawDword(MM8ItemDword::FLAGS, 0x98765432);
    raw.setRawByte(MM8ItemByte::MAX_CHARGES, maximum);
    raw.setRawByte(MM8ItemByte::OWNER, 201);
    raw.setRawByte(MM8ItemByte::PADDING, padding);
    applyMM8WorldItem(raw, mm8::liveInventoryContext(), item);
}

static void enterProducerHouse(EngineController &game, Vec3f doorstep) {
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), doorstep, 180);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

GAME_TEST(MM8ItemProducers, AuthoredRosterItemsAndGeneratedEventOverridesRetainTheirNativeOwners) {
    createProducerHero(game);
    const auto context = mm8::liveInventoryContext();
    int rosterItems = 0;
    for (int id = 1; id < 50; ++id) {
        for (auto entry : pParty->pCharacters.rosterAt(id).inventory.entries()) {
            ++rosterItems;
            ASSERT_TRUE(entry->mm8RawRecord.has_value()) << id;
            EXPECT_EQ(entry->mm8RawRecord->rawDword(MM8ItemDword::NUMBER), std::to_underlying(entry->itemId));
            EXPECT_TRUE(entry->IsIdentified());
            const auto captured = captureMM8WorldItem(*entry, context);
            if (entry.zone() == INVENTORY_ZONE_EQUIPMENT)
                EXPECT_EQ(captured.rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(entry.slot()));
        }
    }
    EXPECT_GT(rosterItems, 0);

    pParty->takeHoldingItem();
    constexpr int seed = 7137;
    const ItemId finalId = ITEM_POTION_CURE_WOUNDS;
    grng->seed(seed);
    Item generated;
    pItemTable->generateItem(static_cast<ItemTreasureLevel>(3), RANDOM_ITEM_SWORD, &generated);
    auto expected = captureMM8WorldItem(generated, context);
    expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(finalId));
    const int expectedNextRandom = grng->peek(1000000);
    grng->seed(seed);
    EvtInstruction reward(EVENT_GiveItem);
    reward.data.give_item_descr.treasure_level = static_cast<ItemTreasureLevel>(3);
    reward.data.give_item_descr.treasure_type = RANDOM_ITEM_SWORD;
    reward.data.give_item_descr.item_id = finalId;
    EvtInterpreter interpreter;
    EXPECT_EQ(interpreter.executeInstruction(reward).type, EVT_FLOW_NEXT);
    EXPECT_EQ(pParty->pPickedItem.itemId, finalId);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord.has_value());
    EXPECT_EQ(producerBytes(captureMM8WorldItem(pParty->pPickedItem, context)), producerBytes(expected));
    EXPECT_EQ(grng->peek(1000000), expectedNextRandom);
}

GAME_TEST(MM8ItemProducers, FixedEventRewardsBindExplicitDefaultNullBeforePostGeneration) {
    createProducerHero(game);
    Character &hero = pParty->pCharacters[0];
    const auto context = mm8::liveInventoryContext();
    setEvtVariable(hero, VAR_PlayerItemInHands, 617);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord.has_value());
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(617));
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context).rawDword(MM8ItemDword::NUMBER), 617);
    pParty->takeHoldingItem();
    addEvtVariable(hero, VAR_PlayerItemInHands, 618);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord.has_value());
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(618));
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context).rawDword(MM8ItemDword::NUMBER), 618);
    EXPECT_TRUE(pParty->pPickedItem.IsIdentified());
    pParty->takeHoldingItem();
    const int beforePotionRandom = grng->peek(1000000);
    addEvtVariable(hero, VAR_PlayerItemInHands, std::to_underlying(ITEM_POTION_CURE_WOUNDS));
    EXPECT_EQ(pParty->pPickedItem.potionPower, 0); // Native Add does not roll potion power or call InitSpecial.
    EXPECT_EQ(grng->peek(1000000), beforePotionRandom);
    pParty->takeHoldingItem();
    Item wand;
    constexpr ItemId wandId = static_cast<ItemId>(152);
    mm8::setItemIdIntoNull(&wand, wandId);
    ASSERT_EQ(pItemTable->items[wandId].type, ITEM_TYPE_WAND);
    grng->seed(2159);
    const int expectedCharges = std::max(1, grng->random(6) + wand.GetDamageMod() + 1);
    const int afterWandRandom = grng->peek(1000000);
    grng->seed(2159);
    addEvtVariable(hero, VAR_PlayerItemInHands, std::to_underlying(wandId));
    EXPECT_EQ(pParty->pPickedItem.numCharges, expectedCharges);
    EXPECT_EQ(pParty->pPickedItem.maxCharges, expectedCharges);
    EXPECT_EQ(grng->peek(1000000), afterWandRandom);
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context).rawByte(MM8ItemByte::MAX_CHARGES), expectedCharges);
    pParty->takeHoldingItem();
    const auto legacyArtifacts = pParty->isArtifactGenerated;
    pParty->mm8GeneratedArtifacts[42] = false;
    setEvtVariable(hero, VAR_PlayerItemInHands, 542);
    EXPECT_TRUE(pParty->mm8GeneratedArtifacts[42]);
    EXPECT_EQ(pParty->isArtifactGenerated, legacyArtifacts);
    pParty->takeHoldingItem();
    pParty->mm8GeneratedArtifacts[0] = false;
    addEvtVariable(hero, VAR_PlayerItemInHands, 500);
    EXPECT_TRUE(pParty->mm8GeneratedArtifacts[0]);
    EXPECT_EQ(pParty->isArtifactGenerated, legacyArtifacts);
    const auto artifact = captureMM8WorldItem(pParty->pPickedItem, context);
    EXPECT_EQ(artifact.rawDword(MM8ItemDword::ENCHANTMENT), 0);
    EXPECT_EQ(artifact.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT), 0);
}

GAME_TEST(MM8ItemProducers, GuildShelfResetRetainsNativeMaximumAndPaddingThroughOrdinaryPurchase) {
    createProducerHero(game);
    constexpr HouseId guild = static_cast<HouseId>(139);
    auto &shelf = pParty->mm8SpellBooksInGuilds[std::to_underlying(guild) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)][std::to_underlying(MAGIC_SCHOOL_FIRE)];
    seedProducerNull(&shelf[0], 37, 91);
    pParty->SetGold(100000);
    enterProducerHouse(game, Vec3f(4400, 11280, 992));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const ItemId purchasedId = shelf[0].itemId;
    ASSERT_NE(purchasedId, ITEM_NULL);
    const auto before = captureMM8WorldItem(shelf[0], mm8::liveInventoryContext());
    EXPECT_EQ(before.rawByte(MM8ItemByte::MAX_CHARGES), 37);
    EXPECT_EQ(before.rawByte(MM8ItemByte::PADDING), 91);
    EXPECT_EQ(before.rawByte(MM8ItemByte::OWNER), 0);
    EXPECT_EQ(before.rawDword(MM8ItemDword::FLAGS), 1);
    GraphicsImage *icon = assets->getIcon(shelf[0].GetIconName());
    game.pressAndReleaseButton(BUTTON_LEFT, 32 + icon->width() / 2, 206 - icon->height() / 2);
    game.tick();
    EXPECT_EQ(shelf[0].itemId, ITEM_NULL);
    const auto purchased = pParty->pCharacters[0].inventory.find(purchasedId);
    ASSERT_TRUE(static_cast<bool>(purchased));
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*purchased, mm8::liveInventoryContext())), producerBytes(before));
}

GAME_TEST(MM8ItemProducers, AlchemistFixedStockUsesCurrentPersistentNullSeeds) {
    createProducerHero(game);
    constexpr HouseId alchemist = static_cast<HouseId>(42);
    auto &standard = pParty->standartItemsInShops[alchemist];
    auto &special = pParty->specialItemsInShops[alchemist];
    seedProducerNull(&standard[0], 51, 73);
    seedProducerNull(&special[0], 29, 67);
    enterProducerHouse(game, Vec3f(5688, 9168, 736));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    EXPECT_EQ(standard[0].itemId, ITEM_POTION_BOTTLE);
    const auto context = mm8::liveInventoryContext();
    const auto bottle = captureMM8WorldItem(standard[0], context);
    const auto recipe = captureMM8WorldItem(special[0], context);
    EXPECT_EQ(bottle.rawByte(MM8ItemByte::MAX_CHARGES), 51);
    EXPECT_EQ(bottle.rawByte(MM8ItemByte::PADDING), 73);
    EXPECT_EQ(bottle.rawByte(MM8ItemByte::OWNER), 0);
    EXPECT_EQ(recipe.rawByte(MM8ItemByte::MAX_CHARGES), 29);
    EXPECT_EQ(recipe.rawByte(MM8ItemByte::PADDING), 67);
    EXPECT_GE(std::to_underlying(special[0].itemId), 700);
    EXPECT_LE(std::to_underlying(special[0].itemId), 731);
    for (int slot = 0; slot < 12; ++slot) {
        EXPECT_TRUE(standard[slot].mm8RawRecord.has_value());
        EXPECT_TRUE(special[slot].mm8RawRecord.has_value());
    }
}

GAME_TEST(MM8ItemProducers, RightClickBrewingPreservesSourceBytesWhileChangingNumberAndPower) {
    createProducerHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(3, MASTERY_NOVICE));
    const auto bottle = mm8::addItemById(&hero.inventory, ITEM_POTION_BOTTLE, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(bottle));
    bottle->maxCharges = 17;
    bottle->mm8RawRecord->setRawByte(MM8ItemByte::BODY_SLOT, 103);
    bottle->mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 201);
    bottle->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 193);
    Item reagent;
    mm8::setItemIdIntoNull(&reagent, ITEM_REAGENT_WIDOWSWEEP_BERRIES, std::to_underlying(ITEM_IDENTIFIED));
    const int power = 3 + reagent.GetReagentPower();
    const auto context = mm8::liveInventoryContext();
    auto expected = captureMM8WorldItem(*bottle, context);
    expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(ITEM_POTION_CURE_WOUNDS));
    expected.setRawDword(MM8ItemDword::ENCHANTMENT, power);
    pParty->setHoldingItem(reagent);
    game.goToInventory(0);
    game.pressButton(BUTTON_RIGHT, 30, 33);
    game.tick(); // Inventory actions run while the popup is held, unlike portrait press-time actions.
    game.releaseButton(BUTTON_RIGHT, 30, 33);
    game.tick();
    EXPECT_EQ(bottle->itemId, ITEM_POTION_CURE_WOUNDS);
    EXPECT_EQ(bottle->potionPower, power);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*bottle, context)), producerBytes(expected));
}

GAME_TEST(MM8ItemProducers, CatalystTransformKeepsSourceAndFullPackHasNoReturnedBottleFallback) {
    createProducerHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto catalyst = mm8::addItemById(&hero.inventory, ITEM_POTION_CATALYST, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(catalyst));
    catalyst->potionPower = 40;
    catalyst->mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 173);
    catalyst->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 219);
    const auto context = mm8::liveInventoryContext();
    auto expected = captureMM8WorldItem(*catalyst, context);
    expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(ITEM_POTION_CURE_WOUNDS));
    while (mm8::addItemById(&hero.inventory, ITEM_REAGENT_WIDOWSWEEP_BERRIES)) {}
    ASSERT_FALSE(hero.inventory.canAdd(context.definition(ITEM_POTION_BOTTLE).footprint));
    const int count = hero.inventory.size();
    Item potion;
    mm8::setItemIdIntoNull(&potion, ITEM_POTION_CURE_WOUNDS, std::to_underlying(ITEM_IDENTIFIED));
    potion.potionPower = 5;
    pParty->setHoldingItem(potion);
    game.goToInventory(0);
    game.pressButton(BUTTON_RIGHT, 30, 33);
    game.tick(); // Inventory actions run while the popup is held, unlike portrait press-time actions.
    game.releaseButton(BUTTON_RIGHT, 30, 33);
    game.tick();
    EXPECT_EQ(catalyst->itemId, ITEM_POTION_CURE_WOUNDS);
    EXPECT_EQ(catalyst->potionPower, 40);
    EXPECT_EQ(hero.inventory.size(), count);
    EXPECT_FALSE(static_cast<bool>(hero.inventory.find(ITEM_POTION_BOTTLE)));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*catalyst, context)), producerBytes(expected));
}

GAME_TEST(MM8ItemProducers, UnsupportedCursorAndReturnedBottleSeedRefuseBeforeAnyAlchemyPublication) {
    createProducerHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto catalyst = mm8::addItemById(&hero.inventory, ITEM_POTION_CATALYST, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(catalyst));
    catalyst->potionPower = 40;
    Item potion;
    mm8::setItemIdIntoNull(&potion, ITEM_POTION_CURE_WOUNDS, std::to_underlying(ITEM_IDENTIFIED));
    potion.potionPower = 5;
    pParty->setHoldingItem(potion);
    game.goToInventory(0);
    const auto context = mm8::liveInventoryContext();
    const auto before = producerBytes(captureMM8WorldItem(*catalyst, context));
    const int count = hero.inventory.size();
    pParty->pPickedItem.maxCharges = 256;
    game.runGameRoutine([&] {
        mouse->setPosition(Pointi(30, 33));
        rightClickItemActionPerformed = false;
        EXPECT_THROW(UI_OnMouseRightClick(Pointi(30, 33)), Exception);
    });
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*catalyst, context)), before);
    EXPECT_EQ(hero.inventory.size(), count);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_CURE_WOUNDS);
    EXPECT_EQ(pParty->pPickedItem.maxCharges, 256);
    pParty->pPickedItem.maxCharges = 0; // Restore a capturable cursor before the second independent refusal.

    const auto placeholder = mm8::addItemById(&hero.inventory, ITEM_REAGENT_WIDOWSWEEP_BERRIES);
    ASSERT_TRUE(static_cast<bool>(placeholder));
    Item &vacant = *placeholder; // Stable physical-record reference, including after take makes it null.
    (void) hero.inventory.take(placeholder);
    ASSERT_TRUE(vacant.mm8RawRecord.has_value());
    vacant.mm8RawRecord->setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 73);
    const auto nullBefore = producerBytes(*vacant.mm8RawRecord);
    const auto heldBefore = producerBytes(captureMM8WorldItem(pParty->pPickedItem, context));
    game.runGameRoutine([&] {
        mouse->setPosition(Pointi(30, 33));
        rightClickItemActionPerformed = false;
        EXPECT_THROW(UI_OnMouseRightClick(Pointi(30, 33)), Exception);
    });
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*catalyst, context)), before);
    EXPECT_EQ(hero.inventory.size(), count);
    EXPECT_EQ(producerBytes(captureMM8WorldItem(pParty->pPickedItem, context)), heldBefore);
    EXPECT_EQ(producerBytes(*vacant.mm8RawRecord), nullBefore);
    vacant.mm8RawRecord->setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0);
}

GAME_TEST(MM8ItemProducers, OrdinaryMixUsesNativePowerArithmeticAndReturnedBottleDestinationSeed) {
    createProducerHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto clicked = mm8::addItemById(&hero.inventory, ITEM_POTION_CURE_WOUNDS, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(clicked));
    clicked->potionPower = std::numeric_limits<int>::max();
    const auto placeholder = mm8::addItemById(&hero.inventory, ITEM_REAGENT_WIDOWSWEEP_BERRIES);
    ASSERT_TRUE(static_cast<bool>(placeholder));
    placeholder->maxCharges = 13;
    placeholder->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 71);
    (void) hero.inventory.take(placeholder);
    const ItemId product = pItemTable->potionCombination[ITEM_POTION_MAGIC][ITEM_POTION_CURE_WOUNDS];
    ASSERT_NE(product, ITEM_NULL);
    ASSERT_EQ(pItemTable->items[product].type, ITEM_TYPE_POTION);
    const auto context = mm8::liveInventoryContext();
    auto expected = captureMM8WorldItem(*clicked, context);
    expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(product));
    expected.setRawDword(MM8ItemDword::ENCHANTMENT, UINT32_MAX); // INT_MAX + INT_MAX wraps to-2, divided by2.
    Item held;
    mm8::setItemIdIntoNull(&held, ITEM_POTION_MAGIC, std::to_underlying(ITEM_IDENTIFIED));
    held.potionPower = std::numeric_limits<int>::max();
    pParty->setHoldingItem(held);
    game.goToInventory(0);
    game.pressButton(BUTTON_RIGHT, 30, 33);
    game.tick(); // Inventory actions run while the popup is held, unlike portrait press-time actions.
    game.releaseButton(BUTTON_RIGHT, 30, 33);
    game.tick();
    EXPECT_EQ(clicked->itemId, product);
    EXPECT_EQ(clicked->potionPower, -1);
    EXPECT_EQ(producerBytes(captureMM8WorldItem(*clicked, context)), producerBytes(expected));
    const auto bottle = hero.inventory.entry(placeholder.index());
    ASSERT_TRUE(static_cast<bool>(bottle));
    EXPECT_EQ(bottle->itemId, ITEM_POTION_BOTTLE);
    const auto returned = captureMM8WorldItem(*bottle, context);
    EXPECT_EQ(returned.rawByte(MM8ItemByte::MAX_CHARGES), 13);
    EXPECT_EQ(returned.rawByte(MM8ItemByte::PADDING), 71);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}
