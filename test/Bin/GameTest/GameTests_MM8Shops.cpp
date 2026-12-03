#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8ShopRules.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/Houses/Shops.h"
#include "Utility/ScopeGuard.h"

static void enterShop(EngineController &game, HouseId house) {
    pack_test::enterOutdoorHouse(game, "out01.odm", house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static void inventoryService(EngineController &game, HouseId house, int option) {
    enterShop(game, house);
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", option));
    game.tick();
}

static Pointi itemPixel(InventoryEntry entry) {
    const auto cell = entry.geometry().topLeft();
    return {6 + cell.x * 32 + 16, 32 + cell.y * 32 + 16};
}

static void clickItem(EngineController &game, Pointi point) {
    game.moveMouse(point);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
}

GAME_TEST(MM8Shops, NativePriceTruncationPrecedesMerchantAndBuyingCostsAtLeastOne) {
    // Native buy and sell arithmetic truncates its components before the Merchant adjustment, unlike MM7's shared formulas.
    EXPECT_TRUE(engine->config->gameplay.FixMM8ArtifactShopServices.value());
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    currentLocationInfo().reputation = 0;
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue(8, MASTERY_EXPERT));
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR],
        pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_EXPERT, 6));
    ASSERT_EQ(PriceCalculator::playerMerchant(&hero), 29);
    EXPECT_EQ(PriceCalculator::itemBuyingPriceForPlayer(&hero, 101, 2.5f), 178);
    EXPECT_EQ(PriceCalculator::itemBuyingPriceForPlayer(&hero, 0, 2.0f), 1);
    hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Reset();
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue(1, MASTERY_NOVICE));
    ASSERT_EQ(PriceCalculator::playerMerchant(&hero), 8);
    auto &definition = pItemTable->items[static_cast<ItemId>(1)];
    const int oldValue = definition.baseValue;
    ScopeGuard restore([&] { definition.baseValue = oldValue; });
    definition.baseValue = 107; // Explicit value fixture isolates the independently observed native truncation order.
    Item item;
    mm8::setItemIdIntoNull(&item, static_cast<ItemId>(1), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_EQ(item.GetValue(), 107);
    EXPECT_EQ(PriceCalculator::itemSellingPriceForPlayer(&hero, item, 2.0f), 34);
    item.SetBroken();
    EXPECT_EQ(PriceCalculator::itemSellingPriceForPlayer(&hero, item, 2.0f), 1);
}

static void checkArtifactServices(EngineController &game, const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    const bool oldFix = engine->config->gameplay.FixMM8ArtifactShopServices.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8ArtifactShopServices.setValue(oldFix); });
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    for (bool corrected : {false, true}) {
        engine->config->gameplay.FixMM8ArtifactShopServices.setValue(corrected);
        for (int number : {529, 538, 539, 542}) {
            SCOPED_TRACE(fmt::format("item={}, corrected={}", number, corrected));
            enterShop(game, static_cast<HouseId>(1));
            currentLocationInfo().reputation = 0;
            hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
            auto entry = mm8::addItemById(&hero.inventory, static_cast<ItemId>(number));
            ASSERT_TRUE(static_cast<bool>(entry));
            mm8::initializeSpecialItem(entry.get());
            entry->SetBroken();
            const Pointi point = itemPixel(entry);
            const bool canService = number < 538 || corrected;
            const bool canSell = canService && pItemTable->items[entry->itemId].baseValue > 0;
            inventoryService(game, static_cast<HouseId>(1), 1);
            pParty->SetGold(74);
            const auto time = pParty->GetPlayingTime();
            clickItem(game, point);
            EXPECT_FALSE(entry->IsIdentified());
            EXPECT_EQ(pParty->GetGold(), 74);
            EXPECT_EQ(pParty->GetPlayingTime(), time);
            pParty->SetGold(100000);
            const auto phrase = hero.SelectPhrasesTransaction(entry.get(), HOUSE_TYPE_WEAPON_SHOP, static_cast<HouseId>(1), SHOP_SCREEN_IDENTIFY);
            EXPECT_EQ(phrase, canService ? MERCHANT_PHRASE_PRICE : MERCHANT_PHRASE_INVALID_ACTION);
            clickItem(game, point);
            EXPECT_EQ(entry->IsIdentified(), canService);
            EXPECT_EQ(pParty->GetGold(), canService ? 99925 : 100000);
            EXPECT_EQ(pParty->GetPlayingTime(), time);
            inventoryService(game, static_cast<HouseId>(1), 2);
            const int repair = std::max(1, static_cast<int>(entry->GetValue() / 4.5));
            pParty->SetGold(repair - 1);
            const Time repairTime = pParty->GetPlayingTime();
            clickItem(game, point);
            EXPECT_TRUE(entry->IsBroken());
            EXPECT_EQ(pParty->GetGold(), repair - 1);
            EXPECT_EQ(pParty->GetPlayingTime(), repairTime);
            pParty->SetGold(100000);
            game.moveMouse(point);
            game.tick();
            if (capture && number == 538)
                capture(corrected ? "corrected-offer" : "native-refusal");
            clickItem(game, point);
            EXPECT_EQ(entry->IsBroken(), !canService);
            EXPECT_EQ(entry->IsIdentified(), canService);
            EXPECT_EQ(pParty->GetGold(), canService ? 100000 - repair : 100000);
            if (capture && number == 538 && corrected)
                capture("repaired");
            inventoryService(game, static_cast<HouseId>(1), 0);
            pParty->SetGold(100000);
            const auto sellPhrase = hero.SelectPhrasesTransaction(entry.get(), HOUSE_TYPE_WEAPON_SHOP, static_cast<HouseId>(1), SHOP_SCREEN_SELL);
            EXPECT_EQ(sellPhrase, canSell ? MERCHANT_PHRASE_PRICE : MERCHANT_PHRASE_INVALID_ACTION);
            const int sale = std::max(1, static_cast<int>(entry->GetValue() / 3.5));
            clickItem(game, point);
            EXPECT_EQ(static_cast<bool>(hero.inventory.find(static_cast<ItemId>(number))), !canSell);
            EXPECT_EQ(pParty->GetGold(), canSell ? 100000 + sale : 100000);
            if (canSell) {
                clickItem(game, point);
                EXPECT_EQ(pParty->GetGold(), 100000 + sale);
            }
            if (auto retained = hero.inventory.find(static_cast<ItemId>(number)))
                hero.inventory.take(retained);
        }
    }
}

GAME_TEST(MM8Shops, NativeArtifactBoundaryAndGrayFaceServicesUseActualInput) {
    // MM7's artifact cutoff rejected valid MM8 stock, and MM8's original later cutoff needs its independently switchable correction.
    checkArtifactServices(game);
}

GAME_TEST(MM8Shops, FourShopFamiliesBuyRefuseInsufficientGoldAndSellBackOnce) {
    // Native weapon, armor, magic and alchemy shelves use their own item shapes and preserve stock on an unpaid click.
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    for (int houseNumber : {1, 15, 29, 42}) {
        const HouseId house = static_cast<HouseId>(houseNumber);
        SCOPED_TRACE(houseNumber);
        enterShop(game, house);
        currentLocationInfo().reputation = 0;
        hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick();
        const Item item = pParty->standartItemsInShops[house][0];
        ASSERT_NE(item.itemId, ITEM_NULL);
        GraphicsImage *icon = shop_ui_items_in_store[0];
        ASSERT_NE(icon, nullptr);
        const auto type = houseTable[house].uType;
        Pointi point;
        if (type == HOUSE_TYPE_WEAPON_SHOP)
            point = {60, weaponYPos[0] + 30 + icon->height() / 2};
        else if (type == HOUSE_TYPE_ARMOR_SHOP)
            point = {86, std::clamp(98 - icon->height() / 2, 8, 98)};
        else
            point = {40, std::clamp(152 - icon->height() / 2, 8, 152)};
        const int price = std::max(1, static_cast<int>(item.GetValue() * houseTable[house].fPriceMultiplier));
        const auto previous = std::ranges::distance(hero.inventory.entries());
        std::vector<int> occupied;
        for (const auto &entry : hero.inventory.entries())
            occupied.push_back(entry.index());
        pParty->SetGold(price - 1);
        clickItem(game, point);
        EXPECT_EQ(pParty->standartItemsInShops[house][0].itemId, item.itemId);
        EXPECT_EQ(std::ranges::distance(hero.inventory.entries()), previous);
        EXPECT_EQ(pParty->GetGold(), price - 1);
        pParty->SetGold(price);
        clickItem(game, point);
        ASSERT_EQ(pParty->standartItemsInShops[house][0].itemId, ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(std::ranges::distance(hero.inventory.entries()), previous + 1);
        auto entries = hero.inventory.entries();
        const auto purchased = std::ranges::find_if(entries, [&](const auto &entry) {
            return entry->itemId == item.itemId && !std::ranges::contains(occupied, entry.index());
        });
        ASSERT_NE(purchased, entries.end());
        const Pointi backpack = itemPixel(*purchased);
        inventoryService(game, house, 0);
        const int sale = std::max(1, static_cast<int>(item.GetValue() / (houseTable[house].fPriceMultiplier + 2.0)));
        clickItem(game, backpack);
        EXPECT_EQ(std::ranges::distance(hero.inventory.entries()), previous);
        EXPECT_EQ(pParty->GetGold(), sale);
        clickItem(game, backpack);
        EXPECT_EQ(pParty->GetGold(), sale);
    }
}

GAME_TEST(MM8Shops, RecipesKeepNativeQuoteAndActionDistinctionAndWrongShopAndStolenItemsRefuse) {
    // Native GOG recipe quotes do not imply a sale, and incompatible or stolen items never change inventory or gold.
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    auto recipe = mm8::addItemById(&hero.inventory, static_cast<ItemId>(700), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(recipe));
    inventoryService(game, static_cast<HouseId>(42), 0);
    EXPECT_EQ(hero.SelectPhrasesTransaction(recipe.get(), HOUSE_TYPE_ALCHEMY_SHOP, static_cast<HouseId>(42), SHOP_SCREEN_SELL), MERCHANT_PHRASE_PRICE);
    pParty->SetGold(100);
    clickItem(game, itemPixel(recipe));
    EXPECT_TRUE(static_cast<bool>(hero.inventory.find(static_cast<ItemId>(700))));
    EXPECT_EQ(pParty->GetGold(), 100);
    auto dagger = mm8::addItemById(&hero.inventory, static_cast<ItemId>(529), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(static_cast<bool>(dagger));
    inventoryService(game, static_cast<HouseId>(15), 0);
    EXPECT_EQ(hero.SelectPhrasesTransaction(dagger.get(), HOUSE_TYPE_ARMOR_SHOP, static_cast<HouseId>(15), SHOP_SCREEN_SELL), MERCHANT_PHRASE_INCOMPATIBLE_ITEM);
    clickItem(game, itemPixel(dagger));
    EXPECT_EQ(pParty->GetGold(), 100);
    EXPECT_TRUE(static_cast<bool>(hero.inventory.find(static_cast<ItemId>(529))));
    dagger->SetStolen();
    inventoryService(game, static_cast<HouseId>(1), 0);
    EXPECT_EQ(hero.SelectPhrasesTransaction(dagger.get(), HOUSE_TYPE_WEAPON_SHOP, static_cast<HouseId>(1), SHOP_SCREEN_SELL), MERCAHNT_PHRASE_STOLEN_ITEM);
    clickItem(game, itemPixel(dagger));
    EXPECT_EQ(pParty->GetGold(), 100);
    EXPECT_TRUE(static_cast<bool>(hero.inventory.find(static_cast<ItemId>(529))));
}

GAME_TEST(MM8Shops, DISABLED_ArtifactServiceCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_SHOP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkArtifactServices(game, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}

static void expectRetainedShopItems(bool sold) {
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    const auto &hero = pParty->pCharacters[0];
    const auto repaired = hero.inventory.find(static_cast<ItemId>(538));
    EXPECT_EQ(static_cast<bool>(repaired), !sold);
    if (repaired) {
        EXPECT_TRUE(repaired->IsIdentified());
        EXPECT_FALSE(repaired->IsBroken());
    }
    const auto zeroValue = hero.inventory.find(static_cast<ItemId>(539));
    ASSERT_TRUE(static_cast<bool>(zeroValue));
    EXPECT_TRUE(zeroValue->IsIdentified());
    EXPECT_FALSE(zeroValue->IsBroken());
    EXPECT_EQ(pParty->GetGold(), sold ? 10761 : 7333);
}

GAME_TEST(MM8ShopProfile, DISABLED_WriteProfile) {
    // Ordinary repair input for explicit artifact/funds fixtures survives a native Save-menu transaction.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    engine->config->gameplay.FixMM8ArtifactShopServices.setValue(true);
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    inventoryService(game, static_cast<HouseId>(1), 2);
    currentLocationInfo().reputation = 0;
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    pParty->SetGold(10000);
    for (int number : {538, 539}) {
        auto entry = mm8::addItemById(&hero.inventory, static_cast<ItemId>(number), std::to_underlying(ITEM_BROKEN));
        ASSERT_TRUE(static_cast<bool>(entry));
        mm8::initializeSpecialItem(entry.get());
        clickItem(game, itemPixel(entry));
        EXPECT_TRUE(entry->IsIdentified());
        EXPECT_FALSE(entry->IsBroken());
    }
    expectRetainedShopItems(false);
    game.goToGame();
    saveClassProfile(game, true);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ShopProfile, DISABLED_ContinueProfile) {
    // Fresh normal menu loading preserves repaired artifacts and permits exactly one subsequent sale.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMM8ArtifactShopServices.value());
    loadClassProfile(game, "save000.mm8");
    expectRetainedShopItems(false);
    auto &hero = pParty->pCharacters[0];
    inventoryService(game, static_cast<HouseId>(1), 0);
    const auto entry = hero.inventory.find(static_cast<ItemId>(538));
    ASSERT_TRUE(static_cast<bool>(entry));
    const Pointi point = itemPixel(entry);
    clickItem(game, point);
    expectRetainedShopItems(true);
    clickItem(game, point);
    expectRetainedShopItems(true);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ShopProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process observes the retained result without rewriting a primary or backup slot.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMM8ArtifactShopServices.value());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    expectRetainedShopItems(true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
