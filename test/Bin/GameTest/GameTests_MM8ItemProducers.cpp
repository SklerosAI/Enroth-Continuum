#include <algorithm>
#include <array>
#include <memory>
#include <vector>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Timer.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "Io/Mouse.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIPopup.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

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

static std::string producerTopicMessage(int eventId) {
    // Text of the global event's ShowMessage step.
    for (const EvtInstruction &instruction : engine->_globalEventMap.function(eventId))
        if (instruction.opcode == EVENT_ShowMessage)
            return pNPCTopics[instruction.data.text_id - 1].pText;
    throw Exception("Global event {} shows no message", eventId);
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


GAME_TEST(MM8RewardCursorConflicts, EveryNativeEventPublicationOpcodeKeepsHeldOwnersAcrossAllOccupiedPartyCapacities) {
    ASSERT_NO_FATAL_FAILURE(createProducerHero(game));
    const std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
    const auto context = mm8::liveInventoryContext();
    Item filler;
    for (int native = 2; native < 500; ++native) {
        Item candidate;
        mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(native), 1);
        if (candidate.type() != ITEM_TYPE_GOLD && candidate.inventorySize() == Sizei(1, 1)) {
            filler = candidate;
            break;
        }
    }
    ASSERT_NE(filler.itemId, ITEM_NULL);
    int rows = 0;
    for (int size = 1; size <= 5; ++size) {
        pParty->pCharacters.setActiveRosterIds(std::span(roster).first(size));
        pParty->setActiveCharacterIndex(0);
        for (int freeSlot = -1; freeSlot < size; ++freeSlot) {
            for (int opcode = 0; opcode < 3; ++opcode) {
                for (bool held : {false, true}) {
                    SCOPED_TRACE(fmt::format("size{} free{} opcode{} held{}", size, freeSlot, opcode, held));
                    pParty->takeHoldingItem();
                    for (int slot = 0; slot < size; ++slot) {
                        auto &body = pParty->pCharacters[slot];
                        body.conditions.resetAll();
                        body.inventory.clear();
                        body.health = body.GetMaxHealth();
                        if (slot != freeSlot) {
                            while (body.inventory.tryAdd(filler)) {}
                            ASSERT_FALSE(body.inventory.findSpace(filler));
                        }
                    }
                    Item source;
                    mm8::setItemIdIntoNull(&source, static_cast<ItemId>(1), 0x80000105u);
                    source.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
                    source.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 16 + rows);
                    const auto sourceRecord = captureMM8WorldItem(source, context);
                    if (held)
                        pParty->setHoldingItem(source);
                    const auto before = ore_test::ownedItems(*pParty);
                    const size_t sprites = pSpriteObjects.size();
                    const auto gold = pParty->GetGold();
                    const auto generated = pParty->mm8GeneratedArtifacts;
                    const auto collected = pParty->mm8ArtifactCollection;
                    if (opcode == 0) {
                        setEvtVariable(pParty->pCharacters[0], VAR_PlayerItemInHands, 617);
                    } else if (opcode == 1) {
                        addEvtVariable(pParty->pCharacters[0], VAR_PlayerItemInHands, 617);
                    } else {
                        EvtInstruction reward(EVENT_GiveItem);
                        reward.data.give_item_descr.treasure_level = ITEM_TREASURE_LEVEL_1;
                        reward.data.give_item_descr.treasure_type = RANDOM_ITEM_SWORD;
                        reward.data.give_item_descr.item_id = static_cast<ItemId>(617);
                        EXPECT_EQ(EvtInterpreter().executeInstruction(reward).type, EVT_FLOW_NEXT);
                    }
                    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(617));
                    EXPECT_EQ(pParty->GetGold(), gold);
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
                    EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
                    auto after = ore_test::ownedItems(*pParty);
                    for (size_t body = 0; body < before.size(); ++body) {
                        auto expected = before[body];
                        if (held && freeSlot >= 0 && body == roster[freeSlot])
                            expected.push_back(sourceRecord);
                        std::ranges::sort(expected, {}, [](const auto &r) { return producerBytes(r); });
                        std::ranges::sort(after[body], {}, [](const auto &r) { return producerBytes(r); });
                        EXPECT_EQ(after[body], expected) << body;
                    }
                    int dropped = 0;
                    for (size_t index = sprites; index < pSpriteObjects.size(); ++index) {
                        if (pSpriteObjects[index].uObjectDescID && pSpriteObjects[index].containing_item.itemId != ITEM_NULL) {
                            ++dropped;
                            EXPECT_EQ(ore_test::nativeItem(pSpriteObjects[index].containing_item), sourceRecord);
                        }
                    }
                    EXPECT_EQ(dropped, held && freeSlot < 0 ? 1 : 0);
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 120);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_reward_opcode_capacity_cursor_rows", rows);
    testing::Test::RecordProperty("actual_ui", false); // Kernel matrix composes with original NPC-input witnesses.
}

GAME_TEST(MM8RewardCursorConflicts, DantillionScrollPerMemberKeepsEveryScrollAndTheHeldItemWithFullPacks) {
    // Dantillion gives each of five members a scroll. With every pack full and an item already held, each scroll
    // and the held item must end up on the cursor or the ground, and asking again must only show the follow-up reply.
    ASSERT_NO_FATAL_FAILURE(createProducerHero(game));
    const std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
    pack_test::setOrder(roster, 0);
    Item filler;
    for (int native = 2; native < 500; ++native) {
        Item candidate;
        mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(native), 1);
        if (candidate.type() != ITEM_TYPE_GOLD && candidate.inventorySize() == Sizei(1, 1)) {
            filler = candidate;
            break;
        }
    }
    ASSERT_NE(filler.itemId, ITEM_NULL);
    for (Character &body : pParty->pCharacters) {
        while (body.inventory.tryAdd(filler)) {}
        ASSERT_FALSE(body.inventory.findSpace(filler));
    }
    pack_test::enterOutdoorHouse(game, "out07.odm", static_cast<HouseId>(391));
    NPCData *dantillion = &pNPCStats->pNPCData.at(54);
    ASSERT_EQ(dantillion->house, static_cast<HouseId>(391));
    ASSERT_EQ(dantillion->dialogue_1_evt_id, 27u);
    const auto resident = std::ranges::find(houseNpcs, dantillion, &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, dantillion);
    Item held;
    mm8::setItemIdIntoNull(&held, static_cast<ItemId>(1));
    game.runGameRoutine([&] { pParty->setHoldingItem(held); });
    const ItemId scroll = static_cast<ItemId>(339);
    auto cursorTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto packsTape = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto groundScrollsTape = tapes.mapItemCount(scroll);
    auto groundHeldTape = tapes.mapItemCount(held.itemId);
    auto goldTape = tapes.gold();
    auto topicTape = tapes.custom([dantillion] { return static_cast<int>(dantillion->dialogue_1_evt_id); });
    auto replyTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();

    pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1);
    pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1);

    EXPECT_EQ(cursorTape, tape(held.itemId, scroll));
    EXPECT_EQ(groundHeldTape.adjacentDeltas(), tape(1));
    EXPECT_EQ(groundScrollsTape.adjacentDeltas(), tape(4)); // The fifth scroll stays on the cursor.
    EXPECT_EQ(packsTape.size(), 1u);
    EXPECT_EQ(goldTape.size(), 1u);
    EXPECT_EQ(topicTape, tape(27, 26));
    EXPECT_CONTAINS(replyTape, producerTopicMessage(27));
    EXPECT_EQ(replyTape.back(), producerTopicMessage(26));
}

namespace provenance_test {
constexpr EvtVariable gateVariable = static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + 74);
class ZeroRandom : public RandomEngine {
 public:
    float randomFloat() override { bounds.push_back(-1); return 0; }
    int random(int hi) override {
        if (hi <= 0)
            throw Exception("Invalid provenance random bound {}", hi);
        bounds.push_back(hi);
        return 0;
    }
    int peek(int) const override { return 0; }
    void seed(int) override { bounds.push_back(-2); }
    std::vector<int> bounds;
};

MM8ItemRecord record(int native, bool retained = false) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, native);
    result.setRawDword(MM8ItemDword::FLAGS, retained ? 0x80000001u : 1u);
    if (retained) {
        result.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
        result.setRawByte(MM8ItemByte::OWNER, 201);
        result.setRawByte(MM8ItemByte::PADDING, 0xA5);
    }
    return result;
}

MM8ItemRecord reward(int native, EvtOpcode opcode) {
    auto result = record(native);
    if (opcode == EVENT_Add && native == 152) {
        result.setRawDword(MM8ItemDword::CHARGES, 36); // Owned native Wand152 has damage modifier35.
        result.setRawByte(MM8ItemByte::MAX_CHARGES, 36);
    } else if (opcode == EVENT_GiveItem) {
        // Native level2 Ring137 factory source has Might1, then only NUMBER is rebound to the authored reward.
        result.setRawDword(MM8ItemDword::FLAGS, 0);
        result.setRawDword(MM8ItemDword::ENCHANTMENT, 1);
        result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 1);
    }
    return result;
}

void install(int event, EvtOpcode opcode, int native, bool authored) {
    EvtInstruction gate(EVENT_Compare);
    gate.data.variable_descr = {gateVariable, 1};
    gate.target_step = 3;
    engine->_localEventMap.add(event, gate);
    EvtInstruction source(opcode);
    source.step = 1;
    if (opcode == EVENT_GiveItem)
        source.data.give_item_descr = {ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, authored ? static_cast<ItemId>(native) : ITEM_NULL};
    else
        source.data.variable_descr = {VAR_PlayerItemInHands, native};
    engine->_localEventMap.add(event, source);
    EvtInstruction paid(EVENT_Set);
    paid.step = 2;
    paid.data.variable_descr = {gateVariable, 1};
    engine->_localEventMap.add(event, paid);
    EvtInstruction end(EVENT_Exit);
    end.step = 3;
    engine->_localEventMap.add(event, end);
}

std::vector<MM8ItemRecord> worldItems() {
    std::vector<MM8ItemRecord> result;
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL)
            result.push_back(ore_test::nativeItem(sprite.containing_item));
    std::ranges::sort(result, {}, producerBytes);
    return result;
}
} // namespace provenance_test

GAME_TEST(MM8ItemProducers, NativeProducerProvenanceAndActualEventRewardsKeepSourceRulesAndPhysicalOwnersDistinct) {
    ASSERT_NO_FATAL_FAILURE(createProducerHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Declared event-only scene, native actor AI is outside the measured reward transaction.
    const auto context = mm8::liveInventoryContext();
    ASSERT_EQ(pItemTable->itemSizes[static_cast<ItemId>(200)], Sizei(1, 1));
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(152)].type, ITEM_TYPE_WAND);
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(152)].damageMod, 35);
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(222)].type, ITEM_TYPE_POTION);
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(538)].rarity, RARITY_SPECIAL);
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(538)].specialEnchantment, ITEM_ENCHANTMENT_ELF_SLAYING);
    int sourceRows = 0;
    game.runGameRoutine([&] {
        for (int native : {152, 222, 538}) {
            for (ItemSource source : {ITEM_SOURCE_MONSTER, ITEM_SOURCE_CHEST}) {
                SCOPED_TRACE(fmt::format("native{} source{}", native, std::to_underlying(source)));
                const auto before = provenance_test::record(native, true);
                Item item;
                applyMM8WorldItem(before, context, &item);
                auto expected = before;
                std::vector<int> bounds;
                if (native == 152) {
                    const int charges = source == ITEM_SOURCE_MONSTER ? 36 : 10;
                    expected.setRawDword(MM8ItemDword::CHARGES, charges);
                    expected.setRawByte(MM8ItemByte::MAX_CHARGES, charges);
                    bounds.push_back(source == ITEM_SOURCE_MONSTER ? 6 : 21);
                } else if (native == 222) {
                    expected.setRawDword(MM8ItemDword::ENCHANTMENT, source == ITEM_SOURCE_MONSTER ? 2 : 5);
                    bounds.push_back(source == ITEM_SOURCE_MONSTER ? 4 : 15);
                } else {
                    expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 63);
                }
                provenance_test::ZeroRandom random;
                {
                    ScopedRollback<RandomEngine *> restore(&grng, &random);
                    item.postGenerate(source);
                }
                EXPECT_EQ(captureMM8WorldItem(item, context), expected);
                EXPECT_EQ(random.bounds, bounds);
                ++sourceRows;
            }
        }
    });
    int face = -1;
    for (int index = 0; index < std::ssize(pOutdoor->faces); ++index)
        if (pOutdoor->faces[index].eventId == 102 && pOutdoor->faces[index].Clickable()) {
            face = index;
            break;
        }
    ASSERT_GE(face, 0);
    int event = 60000;
    while (event <= 65000 && (engine->_localEventMap.hasEvent(event) ||
        std::ranges::any_of(pOutdoor->faces, [event](const BLVFace &value) { return value.eventId == event; })))
        ++event;
    ASSERT_LE(event, 65000);
    const int savedFaceEvent = pOutdoor->faces[face].eventId;
    const auto savedEvents = engine->_localEventMap;
    const auto savedVariables = engine->_persistentVariables.mapVars;
    const auto savedSprites = pSpriteObjects;
    const bool paused = gameTimer->isPaused();
    provenance_test::ZeroRandom random;
    std::unique_ptr<ScopedRollback<RandomEngine *>> randomGuard;
    ScopeGuard restore([&] {
        if (test.isTaping())
            test.stopTaping();
        game.runGameRoutine([&] {
            randomGuard.reset();
            pOutdoor->faces[face].eventId = savedFaceEvent;
            engine->_localEventMap = savedEvents;
            engine->_persistentVariables.mapVars = savedVariables;
            pSpriteObjects = savedSprites;
            gameTimer->setPaused(paused);
        });
    });
    auto messages = tapes.uiMessages();
    test.startTaping();
    int eventRows = 0;
    for (int producer : {0, 1, 2, 3}) {
        const EvtOpcode opcode = producer == 0 ? EVENT_Set : producer == 1 ? EVENT_Add : EVENT_GiveItem;
        const std::vector<int> sources = producer == 3 ? std::vector<int>{137} : std::vector<int>{152, 222, 538};
        for (int native : sources) {
            for (int conflict : {0, 1, 2}) { // Empty cursor, held/free bags, held/full bags.
                SCOPED_TRACE(fmt::format("opcode{} native{} conflict{}", std::to_underlying(opcode), native, conflict));
                game.goToGame();
                game.runGameRoutine([&] {
                    pParty->takeHoldingItem();
                    for (auto &body : pParty->pCharacters) {
                        body.inventory.clear();
                        if (conflict == 2)
                            while (mm8::addItemById(&body.inventory, static_cast<ItemId>(200), std::to_underlying(ITEM_IDENTIFIED))) {}
                    }
                    pSpriteObjects = savedSprites;
                    engine->_localEventMap = savedEvents;
                    engine->_persistentVariables.mapVars[74] = 0;
                    engine->_localEventMap.add(event, EvtInstruction(EVENT_Exit));
                    pOutdoor->faces[face].eventId = static_cast<uint16_t>(event);
                    if (conflict) {
                        Item prior;
                        applyMM8WorldItem(provenance_test::record(2, true), context, &prior);
                        pParty->setHoldingItem(prior);
                    }
                });
                // Position through an Exit-only event before freezing the measured source transaction.
                ASSERT_NO_FATAL_FAILURE(clickEventFace(game, event));
                game.runGameRoutine([&] {
                    engine->_localEventMap = savedEvents;
                    provenance_test::install(event, opcode, native, producer != 3);
                    for (Actor &actor : pActors)
                        actor.aiState = Removed;
                    gameTimer->setPaused(true);
                    random.bounds.clear();
                    randomGuard = std::make_unique<ScopedRollback<RandomEngine *>>(&grng, &random);
                });
                const auto before = ore_test::ownedItems(*pParty);
                const auto world = provenance_test::worldItems();
                const auto witness = provenance_test::record(2, true);
                const auto expected = provenance_test::reward(native, opcode);
                const auto messageCount = messages.flatten().size();
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(2);
                EXPECT_GT(messages.flatten().size(), messageCount);
                EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), expected);
                EXPECT_EQ(engine->_persistentVariables.mapVars[74], 1);
                auto expectedOwned = before;
                if (conflict == 1) {
                    expectedOwned[pParty->pCharacters.rosterIdAt(0)].push_back(witness);
                }
                EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwned);
                auto expectedWorld = world;
                if (conflict == 2) {
                    expectedWorld.push_back(witness);
                    std::ranges::sort(expectedWorld, {}, producerBytes);
                }
                EXPECT_EQ(provenance_test::worldItems(), expectedWorld);
                if (opcode == EVENT_GiveItem)
                    EXPECT_EQ(random.bounds, (std::vector<int>{35, 100, 205, 5}));
                else
                    EXPECT_EQ(random.bounds, opcode == EVENT_Add && native == 152 ? std::vector<int>{6} : std::vector<int>{});
                random.bounds.clear();
                game.pressAndReleaseButton(BUTTON_LEFT); // Declared gate proves no second source publication.
                game.tick(2);
                EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), expected);
                EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwned);
                EXPECT_EQ(provenance_test::worldItems(), expectedWorld);
                EXPECT_TRUE(random.bounds.empty());
                game.runGameRoutine([&] { randomGuard.reset(); });
                game.pressGuiButton("Game_Character1");
                game.tick();
                if (conflict == 2) {
                    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), expected);
                } else {
                    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                    expectedOwned[pParty->pCharacters.rosterIdAt(0)].push_back(expected);
                }
                EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwned);
                EXPECT_EQ(provenance_test::worldItems(), expectedWorld);
                ++eventRows;
            }
        }
    }
    EXPECT_EQ(sourceRows, 6);
    EXPECT_EQ(eventRows, 30);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_monster_chest_source_rows", sourceRows);
    testing::Test::RecordProperty("actual_event_reward_conflict_rows", eventRows);
}
