#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8VendorTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8ShopRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8ServiceRules.h"
#include "Engine/Random/Random.h"
#include "Utility/ScopedRollback.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/ItemGrid.h"
#include "Library/Config/AnyConfigEntry.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

static Recti nativeShelfRect(HouseType type, int slot, GraphicsImage *icon) {
    // MM8-Rel.exe draws armor at 0x4BBADE and magic and alchemy wares at 0x4B664C.
    const int w = icon->width();
    const int h = icon->height();
    if (type == HOUSE_TYPE_ARMOR_SHOP) {
        constexpr std::array<int, 4> centers = {{114, 206, 296, 377}};
        return Recti(centers[slot % 4] - w / 2, slot < 4 ? 121 - h : 166, w, h);
    }
    const int column = slot % 6;
    int x = 40 + 75 * column - w / 2;
    if (column == 0)
        x = std::max(x, 18);
    if (column == 5)
        x = std::min(x, 457 - w);
    return Recti(x, std::max(0, (slot < 6 ? 206 : 352) - h), w, h);
}

static Pointi shelfPixel(HouseType type, int slot, GraphicsImage *icon) {
    if (type == HOUSE_TYPE_WEAPON_SHOP)
        return {60 + 70 * slot, weaponYPos[slot] + 30 + icon->height() / 2};
    return nativeShelfRect(type, slot, icon).center();
}

static int lowerShelfWare(const std::array<Item, 12> &wares) {
    // The first ware on a magic or alchemy shop's lower shelf.
    for (int slot = 6; slot < 12; ++slot)
        if (wares[slot].itemId != ITEM_NULL)
            return slot;
    return -1;
}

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

static void controlClickItem(EngineController &game, Pointi point) {
    // Clicks with Ctrl held, the shop shelf's steal modifier.
    game.moveMouse(point);
    game.tick();
    game.pressKey(PlatformKey::KEY_CONTROL);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.releaseKey(PlatformKey::KEY_CONTROL);
    game.tick();
}

namespace shop_service_test {
using PackRow = std::tuple<int, bool, bool>; // Item number, identified, broken.

static std::vector<PackRow> pack() {
    // The first character's items, sorted.
    std::vector<PackRow> result;
    for (auto entry : pParty->pCharacters[0].inventory.entries())
        result.emplace_back(std::to_underlying(entry->itemId), entry->IsIdentified(), entry->IsBroken());
    std::ranges::sort(result);
    return result;
}

static std::vector<DialogueId> options() {
    // The options the proprietor offers.
    std::vector<DialogueId> result;
    if (pDialogueWindow)
        for (GUIButton *button : pDialogueWindow->vButtons)
            if (button->id.starts_with("HouseDialogue_Option"))
                result.push_back(static_cast<DialogueId>(button->msg_param));
    return result;
}

template<class T>
static void record(AccessibleVector<T> *history, T value) {
    // Appends what a tape would record next, which is nothing for an unchanged value.
    if (history->empty() || history->back() != value)
        history->push_back(std::move(value));
}
} // namespace shop_service_test

struct ShopStockRowReceipt {
    int64_t deadline = 0;
    std::array<std::string, 12> standard;
    std::array<std::string, 12> special;
    bool operator==(const ShopStockRowReceipt &) const = default;
};

using ShopStockReceipt = std::vector<ShopStockRowReceipt>;

static std::string shopStockItemBytes(const MM8ItemRecord &item) {
    const auto bytes = item.bytes();
    return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static ShopStockReceipt liveShopStockReceipt() {
    const auto &context = engine->_mm8SessionResources->view().inventory;
    ShopStockReceipt result(52);
    for (int number = 1; number <= 52; ++number) {
        const HouseId house = static_cast<HouseId>(number);
        auto &row = result[number - 1];
        row.deadline = pParty->PartyTimes.shopNextRefreshTime[house].ticks();
        for (int slot = 0; slot < 12; ++slot) {
            row.standard[slot] = shopStockItemBytes(captureMM8WorldItem(pParty->standartItemsInShops[house][slot], context));
            row.special[slot] = shopStockItemBytes(captureMM8WorldItem(pParty->specialItemsInShops[house][slot], context));
        }
    }
    return result;
}

static ShopStockReceipt savedShopStockReceipt(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Shop stock proof requires its valid primary slot, not backup fallback");
    const MM8PartyRecord record(candidate->session->originalPacket().read("party.bin"));
    auto stores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(record, stores.get());
    ShopStockReceipt result(52);
    for (int number = 1; number <= 52; ++number) {
        auto &row = result[number - 1];
        row.deadline = stores->shopRefreshTicks[number];
        for (int slot = 0; slot < 12; ++slot) {
            row.standard[slot] = shopStockItemBytes(stores->normal[number][slot]);
            row.special[slot] = shopStockItemBytes(stores->special[number][slot]);
        }
    }
    return result;
}

static void seedProfileStockTails(HouseId house, int firstUnusedSlot) {
    const auto &context = engine->_mm8SessionResources->view().inventory;
    for (bool special : {false, true}) {
        auto &bank = special ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
        for (int slot = firstUnusedSlot; slot < 12; ++slot) {
            Item &item = bank[slot];
            ASSERT_EQ(item.itemId, ITEM_NULL);
            ASSERT_TRUE(item.mm8RawRecord);
            auto raw = *item.mm8RawRecord;
            // Explicit opaque-NULL persistence canaries, not generated positive stock.
            raw.setRawByte(MM8ItemByte::PADDING, 0x80 + (special ? 16 : 0) + slot);
            applyMM8WorldItem(raw, context, &item);
        }
    }
}

static void expectProfileStockBoundaries() {
    EXPECT_GT(pParty->PartyTimes.shopNextRefreshTime[static_cast<HouseId>(1)], pParty->GetPlayingTime());
    EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[static_cast<HouseId>(15)].ticks(), -100);
    const auto &context = engine->_mm8SessionResources->view().inventory;
    for (int number : {1, 15}) {
        const HouseId house = static_cast<HouseId>(number);
        const int active = number == 1 ? 6 : 8;
        for (bool special : {false, true}) {
            const auto &bank = special ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
            const auto count = std::ranges::count_if(bank.begin(), bank.begin() + active,
                [](const Item &item) { return item.itemId != ITEM_NULL; });
            EXPECT_EQ(count, active - (number == 1 ? 1 : 0));
            for (int slot = active; slot < 12; ++slot) {
                EXPECT_EQ(bank[slot].itemId, ITEM_NULL);
                const auto raw = captureMM8WorldItem(bank[slot], context);
                EXPECT_EQ(raw.rawByte(MM8ItemByte::PADDING), 0x80 + (special ? 16 : 0) + slot);
            }
        }
    }
}

static void prepareProfileShopStock(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    for (bool special : {false, true}) {
        enterShop(game, static_cast<HouseId>(1));
        currentLocationInfo().reputation = 0;
        hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
        pParty->SetGold(1000000); // Explicit setup funds, separate from the later artifact budget.
        game.pressGuiButton(special ? "HouseDialogue_Option1" : "HouseDialogue_Option0");
        game.tick();
        auto &bank = special ? pParty->specialItemsInShops[static_cast<HouseId>(1)]
                             : pParty->standartItemsInShops[static_cast<HouseId>(1)];
        int slot = -1;
        for (int i = 0; i < 6; ++i) {
            if (bank[i].itemId != ITEM_NULL && bank[i].itemId != static_cast<ItemId>(538) &&
                bank[i].itemId != static_cast<ItemId>(539)) {
                slot = i;
                break;
            }
        }
        ASSERT_GE(slot, 0);
        const ItemId purchasedId = bank[slot].itemId;
        const int price = PriceCalculator::itemBuyingPriceForPlayer(&hero, bank[slot].GetValue(),
            houseTable[static_cast<HouseId>(1)].fPriceMultiplier);
        ASSERT_LE(price, 1000000);
        const auto before = std::ranges::distance(hero.inventory.entries());
        GraphicsImage *icon = shop_ui_items_in_store[slot];
        ASSERT_NE(icon, nullptr);
        clickItem(game, {60 + 70 * slot, weaponYPos[slot] + 30 + icon->height() / 2});
        ASSERT_EQ(bank[slot].itemId, ITEM_NULL);
        EXPECT_EQ(std::ranges::distance(hero.inventory.entries()), before + 1);
        EXPECT_TRUE(static_cast<bool>(hero.inventory.find(purchasedId)));
        EXPECT_EQ(pParty->GetGold(), 1000000 - price);
    }
    seedProfileStockTails(static_cast<HouseId>(1), 6);
    enterShop(game, static_cast<HouseId>(15));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    seedProfileStockTails(static_cast<HouseId>(15), 8);
    // Expired stock must survive normal map load. Buying either shelf later would legitimately refill it.
    pParty->PartyTimes.shopNextRefreshTime[static_cast<HouseId>(15)] = Time::fromTicks(-100);
    expectProfileStockBoundaries();
    game.goToGame();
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
        for (int number : {523, 529, 538, 539, 540, 541, 542}) {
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
        const Pointi point = shelfPixel(type, 0, icon);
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

GAME_TEST(MM8Shops, EachShopFamilyIdentifiesRepairsAndBuysOnlyTheOrdinaryKindsItsMerchantTakes) {
    // Each shop family identifies, repairs and buys the ordinary item kinds its merchant takes, and a refused or unpaid
    // click changes neither the items nor the gold.
    namespace s = shop_service_test;
    struct Kind {
        int number;
        bool broken;
        std::array<bool, 4> taken; // At the weapon, armor, magic and alchemy shop.
    };
    static constexpr std::array<Kind, 9> kinds = {{
        {1, true, {true, false, false, false}}, // Sword.
        {84, true, {false, true, false, false}}, // Leather armor.
        {109, true, {false, true, true, false}}, // Helm, armor of the Misc skill.
        {137, true, {false, false, true, false}}, // Ring.
        {152, true, {false, false, true, false}}, // Wand.
        {177, false, {false, false, true, false}}, // Gem.
        {200, false, {false, false, true, true}}, // Reagent.
        {225, false, {false, false, true, true}}, // Potion.
        {300, false, {false, false, true, false}}, // Spell scroll.
    }};
    static constexpr std::array<int, 4> houses = {1, 15, 29, 42};
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    for (size_t family = 0; family < houses.size(); ++family) {
        SCOPED_TRACE(houses[family]);
        const HouseId house = static_cast<HouseId>(houses[family]);
        const bool alchemist = houseTable[house].uType == HOUSE_TYPE_ALCHEMY_SHOP;
        const auto taken = [family](const Kind &kind) { return kind.taken[family]; };
        hero.inventory.clear();
        std::vector<s::PackRow> model;
        std::map<int, Pointi> pixels;
        for (const Kind &kind : kinds) {
            auto entry = mm8::addItemById(&hero.inventory, static_cast<ItemId>(kind.number));
            ASSERT_TRUE(entry);
            if (kind.broken)
                entry->SetBroken();
            pixels[kind.number] = itemPixel(entry);
            model.emplace_back(kind.number, false, kind.broken);
        }
        const auto setModel = [&](int number, std::optional<std::pair<bool, bool>> state) {
            const auto row = std::ranges::find(model, number, [](const s::PackRow &row) { return std::get<0>(row); });
            if (state)
                *row = s::PackRow(number, state->first, state->second);
            else
                model.erase(row);
        };
        AccessibleVector<int> gold;
        AccessibleVector<std::vector<s::PackRow>> packs;
        s::record(&gold, 0);
        s::record(&packs, model);
        pParty->SetGold(0);
        auto goldTape = tapes.gold();
        auto packTape = tapes.custom(s::pack);
        auto optionsTape = tapes.custom([house] { // Escaping out of the previous shop shows its menus for a frame each.
            return window_SpeakInHouse && window_SpeakInHouse->houseId() == house ? s::options() : std::vector<DialogueId>();
        });
        test.startTaping();

        ASSERT_NO_FATAL_FAILURE(inventoryService(game, house, 1));
        const float multiplier = houseTable[house].fPriceMultiplier;
        clickItem(game, pixels[std::ranges::find_if(kinds, taken)->number]); // Identifying needs gold the party lacks.
        pParty->SetGold(100000);
        int purse = 100000;
        s::record(&gold, purse);
        for (const Kind &kind : kinds) {
            if (taken(kind)) {
                purse -= PriceCalculator::itemIdentificationPriceForPlayer(&hero, multiplier);
                setModel(kind.number, std::pair{true, kind.broken});
                s::record(&gold, purse);
                s::record(&packs, model);
            }
            clickItem(game, pixels[kind.number]);
        }

        if (!alchemist) {
            ASSERT_NO_FATAL_FAILURE(inventoryService(game, house, 2));
            const auto repaired = [&](const Kind &kind) { return taken(kind) && kind.broken; };
            pParty->SetGold(0);
            s::record(&gold, 0);
            clickItem(game, pixels[std::ranges::find_if(kinds, repaired)->number]);
            pParty->SetGold(100000);
            purse = 100000;
            s::record(&gold, purse);
            for (const Kind &kind : kinds) {
                if (repaired(kind)) {
                    const int value = hero.inventory.find(static_cast<ItemId>(kind.number))->GetValue();
                    purse -= PriceCalculator::itemRepairPriceForPlayer(&hero, value, multiplier);
                    setModel(kind.number, std::pair{true, false});
                    s::record(&gold, purse);
                    s::record(&packs, model);
                }
                clickItem(game, pixels[kind.number]);
            }
        }

        ASSERT_NO_FATAL_FAILURE(inventoryService(game, house, 0));
        for (const Kind &kind : kinds) {
            if (taken(kind)) {
                purse += PriceCalculator::itemSellingPriceForPlayer(&hero, *hero.inventory.find(static_cast<ItemId>(kind.number)), multiplier);
                setModel(kind.number, std::nullopt);
                s::record(&gold, purse);
                s::record(&packs, model);
            }
            clickItem(game, pixels[kind.number]);
        }
        test.stopTaping();

        EXPECT_EQ(goldTape, gold);
        EXPECT_EQ(packTape, packs);
        const std::vector<DialogueId> alchemistServices = {DIALOGUE_SHOP_SELL, DIALOGUE_SHOP_IDENTIFY};
        const std::vector<DialogueId> services = {DIALOGUE_SHOP_SELL, DIALOGUE_SHOP_IDENTIFY, DIALOGUE_SHOP_REPAIR};
        EXPECT_CONTAINS(optionsTape, alchemist ? alchemistServices : services);
        if (alchemist) {
            EXPECT_FALSE(optionsTape.contains([](const std::vector<DialogueId> &frame) {
                return std::ranges::contains(frame, DIALOGUE_SHOP_REPAIR);
            })); // Alchemists don't repair.
        }
    }
}

namespace shop_stock_test {
using BankBytes = std::array<std::string, 12>;
using InventoryBytes = std::vector<std::pair<int, std::string>>;

static std::string bytes(const Item &item) {
    const auto record = item.mm8RawRecord ? captureMM8WorldItem(item, mm8::liveInventoryContext())
                                          : captureMM8DefaultNullItem(item);
    return {reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size()};
}

static BankBytes bankBytes(const std::array<Item, 12> &bank) {
    BankBytes result;
    for (size_t i = 0; i < bank.size(); ++i)
        result[i] = bytes(bank[i]);
    return result;
}

static InventoryBytes inventoryBytes(Character &hero) {
    InventoryBytes result;
    for (const auto &entry : hero.inventory.entries())
        result.emplace_back(entry.index(), bytes(*entry));
    return result;
}

static int slotCount(HouseType type) {
    return type == HOUSE_TYPE_WEAPON_SHOP ? 6 : type == HOUSE_TYPE_ARMOR_SHOP ? 8 : 12;
}

static void leaveShelf(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void openShelf(EngineController &game, bool special) {
    game.pressGuiButton(special ? "HouseDialogue_Option1" : "HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void checkPurchase(EngineController &game, HouseId house, bool special, int slot, bool heldCursor = false,
                          const std::function<void()> &captureFull = {}) {
    auto &hero = pParty->pCharacters[0];
    if (heldCursor)
        pParty->takeHoldingItem();
    hero.inventory.clear(); // Disposable test resource fixture; native stock is not replaced.
    enterShop(game, house);
    currentLocationInfo().reputation = 0;
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    pParty->SetBankGold(777);
    openShelf(game, special);
    const auto type = houseTable[house].uType;
    ASSERT_LT(slot, slotCount(type));
    auto &selected = special ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
    auto &other = special ? pParty->standartItemsInShops[house] : pParty->specialItemsInShops[house];
    const Item item = selected[slot];
    ASSERT_NE(item.itemId, ITEM_NULL);
    GraphicsImage *icon = shop_ui_items_in_store[slot];
    ASSERT_NE(icon, nullptr);
    ASSERT_GT(icon->width(), 0);
    ASSERT_GT(icon->height(), 0);
    const Pointi point = shelfPixel(type, slot, icon);
    const auto selectedBefore = bankBytes(selected);
    const auto otherBefore = bankBytes(other);
    const auto deadline = pParty->PartyTimes.shopNextRefreshTime[house];
    const Time time = pParty->GetPlayingTime();
    if (heldCursor) {
        Item held;
        mm8::setItemIdIntoNull(&held, static_cast<ItemId>(617), 0x80000105u);
        held.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        held.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xBD);
        pParty->setHoldingItem(held); // Declared independent held source, never shop stock or payment.
    }
    const auto cursor = bytes(pParty->pPickedItem);
    const auto expectCursor = [&] { EXPECT_EQ(bytes(pParty->pPickedItem), cursor); };
    // All four fixture houses have exact binary multipliers1.5/2; no Merchant/rep bonus.
    const int price = std::max(1, static_cast<int>(static_cast<double>(item.GetValue()) * houseTable[house].fPriceMultiplier));
    ASSERT_GT(price, 0);
    pParty->SetGold(price - 1);
    const auto emptyInventory = inventoryBytes(hero);
    clickItem(game, point);
    expectCursor();
    EXPECT_EQ(bankBytes(selected), selectedBefore);
    EXPECT_EQ(bankBytes(other), otherBefore);
    EXPECT_EQ(inventoryBytes(hero), emptyInventory);
    EXPECT_EQ(pParty->GetGold(), price - 1);
    EXPECT_EQ(pParty->GetBankGold(), 777);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);

    // Fill with this native item's footprint, then prove the target no longer fits.
    // This avoids assuming any particular bottle size or starter inventory contents.
    for (int i = 0; i < hero.inventory.capacity(); ++i) {
        if (!mm8::addItemById(&hero.inventory, item.itemId, std::to_underlying(ITEM_IDENTIFIED)))
            break;
    }
    ASSERT_FALSE(hero.inventory.findSpace(item).has_value());
    const auto fullInventory = inventoryBytes(hero);
    pParty->SetGold(price);
    clickItem(game, point);
    expectCursor();
    EXPECT_EQ(bankBytes(selected), selectedBefore);
    EXPECT_EQ(bankBytes(other), otherBefore);
    EXPECT_EQ(inventoryBytes(hero), fullInventory);
    EXPECT_EQ(pParty->GetGold(), price);
    EXPECT_EQ(pParty->GetBankGold(), 777);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);

    if (captureFull)
        captureFull();
    hero.inventory.clear();
    clickItem(game, point);
    expectCursor();
    ASSERT_EQ(selected[slot].itemId, ITEM_NULL);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetBankGold(), 777);
    EXPECT_EQ(std::ranges::distance(hero.inventory.entries()), 1);
    const auto purchased = hero.inventory.find(item.itemId);
    ASSERT_TRUE(static_cast<bool>(purchased));
    auto expectedPurchased = captureMM8WorldItem(item, mm8::liveInventoryContext());
    expectedPurchased.setRawDword(MM8ItemDword::FLAGS,
        expectedPurchased.rawDword(MM8ItemDword::FLAGS) | std::to_underlying(ITEM_IDENTIFIED));
    const std::string expectedPurchasedBytes(reinterpret_cast<const char *>(expectedPurchased.bytes().data()), expectedPurchased.bytes().size());
    EXPECT_EQ(bytes(*purchased), expectedPurchasedBytes);
    // Native shelf Reset clears36 bytes except maximum charges and padding at25/27.
    auto expectedSelected = selectedBefore;
    expectedSelected[slot] = std::string(MM8ItemRecord::byteSize, '\0');
    expectedSelected[slot][25] = selectedBefore[slot][25];
    expectedSelected[slot][27] = selectedBefore[slot][27];
    EXPECT_EQ(bankBytes(selected), expectedSelected);
    EXPECT_EQ(bankBytes(other), otherBefore);
    const auto boughtInventory = inventoryBytes(hero);
    clickItem(game, point);
    expectCursor();
    EXPECT_EQ(inventoryBytes(hero), boughtInventory);
    EXPECT_EQ(bankBytes(selected), expectedSelected);
    EXPECT_EQ(bankBytes(other), otherBefore);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetBankGold(), 777);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
}
} // namespace shop_stock_test

GAME_TEST(MM8Shops, RefreshDeadlineEqualityPreservesBothBanksAndOneTickAfterRefreshesTogether) {
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    for (int houseNumber : {1, 15, 29, 42}) {
        SCOPED_TRACE(houseNumber);
        const HouseId house = static_cast<HouseId>(houseNumber);
        enterShop(game, house);
        shop_stock_test::openShelf(game, false); // Actual native first generation.
        shop_stock_test::leaveShelf(game);
        auto &standard = pParty->standartItemsInShops[house];
        auto &special = pParty->specialItemsInShops[house];
        const auto type = houseTable[house].uType;
        const int count = shop_stock_test::slotCount(type);
        constexpr int marker = 1234567;
        // Explicit charges markers detect regeneration without relying on random item IDs changing.
        // Seed unused physical tails with a valid retained item, rather than requiring them to be null.
        ASSERT_NE(standard[0].itemId, ITEM_NULL);
        ASSERT_NE(special[0].itemId, ITEM_NULL);
        for (int i = 0; i < 12; ++i) {
            if (i >= count) {
                standard[i] = standard[0];
                special[i] = special[0];
            }
            standard[i].numCharges = marker;
            special[i].numCharges = marker;
        }
        const auto standardBefore = shop_stock_test::bankBytes(standard);
        const auto specialBefore = shop_stock_test::bankBytes(special);
        const auto inventoryBefore = shop_stock_test::inventoryBytes(hero);
        const auto gold = pParty->GetGold();
        const auto bankGold = pParty->GetBankGold();
        pParty->InTheShopFlags[house] = 1;
        const Time equality = pParty->GetPlayingTime();
        pParty->PartyTimes.shopNextRefreshTime[house] = equality;
        for (bool specialTab : {false, true}) {
            shop_stock_test::openShelf(game, specialTab);
            EXPECT_EQ(pParty->GetPlayingTime(), equality); // House input keeps this exact clock fixture paused.
            EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], equality);
            EXPECT_EQ(shop_stock_test::bankBytes(standard), standardBefore);
            EXPECT_EQ(shop_stock_test::bankBytes(special), specialBefore);
            EXPECT_EQ(pParty->InTheShopFlags[house], 1);
            shop_stock_test::leaveShelf(game);
        }
        pParty->playing_time = equality + Duration::fromTicks(1); // Explicit boundary fixture, no travel claim.
        const Time after = pParty->GetPlayingTime();
        shop_stock_test::openShelf(game, true);
        EXPECT_EQ(pParty->GetPlayingTime(), after);
        const Time next = after + Duration::fromDays(houseTable[house].generation_interval_days);
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], next);
        EXPECT_EQ(pParty->InTheShopFlags[house], 0);
        for (int i = 0; i < count; ++i) {
            SCOPED_TRACE(i);
            EXPECT_NE(standard[i].itemId, ITEM_NULL);
            EXPECT_NE(special[i].itemId, ITEM_NULL);
            EXPECT_NE(standard[i].numCharges, marker);
            EXPECT_NE(special[i].numCharges, marker);
            EXPECT_EQ(standard[i].IsIdentified(), type != HOUSE_TYPE_ALCHEMY_SHOP || i >= 6);
            EXPECT_EQ(special[i].IsIdentified(), type != HOUSE_TYPE_ALCHEMY_SHOP || i >= 6);
        }
        const auto standardAfter = shop_stock_test::bankBytes(standard);
        const auto specialAfter = shop_stock_test::bankBytes(special);
        for (int i = count; i < 12; ++i) {
            EXPECT_EQ(standardAfter[i], standardBefore[i]);
            EXPECT_EQ(specialAfter[i], specialBefore[i]);
        }
        shop_stock_test::leaveShelf(game);
        shop_stock_test::openShelf(game, false);
        EXPECT_EQ(shop_stock_test::bankBytes(standard), standardAfter);
        EXPECT_EQ(shop_stock_test::bankBytes(special), specialAfter);
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], next);
        EXPECT_EQ(shop_stock_test::inventoryBytes(hero), inventoryBefore);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetBankGold(), bankGold);
    }
}

GAME_TEST(MM8Shops, SpecialShelvesConserveBothBanksOnFundsAndSpaceRefusalAndPurchaseOnce) {
    createClassProfileHero(game);
    for (int houseNumber : {1, 15, 29, 42}) {
        SCOPED_TRACE(houseNumber);
        shop_stock_test::checkPurchase(game, static_cast<HouseId>(houseNumber), true, houseNumber == 15 ? 4 : 0);
    }
}

GAME_TEST(MM8ShopCursorConflicts, EveryNativeShopFamilyAndBothBanksKeepTheHeldOwnerAcrossPoorFullAndSuccessfulPurchase) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    int groups = 0;
    for (int house : {1, 15, 29, 42}) {
        for (bool special : {false, true}) {
            SCOPED_TRACE(fmt::format("house{} special{}", house, special));
            ASSERT_NO_FATAL_FAILURE(shop_stock_test::checkPurchase(game, static_cast<HouseId>(house), special,
                house == 15 ? 4 : 0, true));
            ++groups;
        }
    }
    EXPECT_EQ(groups, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("held_cursor_shop_bank_groups", groups);
    testing::Test::RecordProperty("actual_poor_full_paid_and_repeat_shelf_clicks", groups * 4);
}

GAME_TEST(MM8Shops, StandardArmorLowerRowConservesBothBanksOnRefusalAndPurchaseOnce) {
    createClassProfileHero(game);
    shop_stock_test::checkPurchase(game, static_cast<HouseId>(15), false, 4);
}

GAME_TEST(MM8Shops, ArmorMagicAndAlchemyWaresStandOnTheNativeShelves) {
    // Armor, magic and alchemy wares were drawn and clicked at MM7's shelf heights, so the alchemist's top row floated above its shelf.
    createClassProfileHero(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int houseNumber : {15, 29, 42}) {
        SCOPED_TRACE(houseNumber);
        const HouseId house = static_cast<HouseId>(houseNumber);
        enterShop(game, house);
        shop_stock_test::openShelf(game, false);
        const auto type = houseTable[house].uType;
        auto &wares = pParty->standartItemsInShops[house];
        for (int slot = 0; slot < shop_stock_test::slotCount(type); ++slot) {
            if (wares[slot].itemId == ITEM_NULL)
                continue;
            GraphicsImage *icon = shop_ui_items_in_store[slot];
            ASSERT_NE(icon, nullptr);
            const Pointi position = nativeShelfRect(type, slot, icon).topLeft();
            EXPECT_TRUE(quads.back().contains([&](const DrawnQuad &quad) {
                return quad.texture == icon->name() && quad.position == position;
            })) << slot;
        }
        const Item item = wares[0];
        ASSERT_NE(item.itemId, ITEM_NULL);
        pParty->pCharacters[0].inventory.clear();
        pParty->SetGold(1000000);
        clickItem(game, shelfPixel(type, 0, shop_ui_items_in_store[0]));
        EXPECT_EQ(wares[0].itemId, ITEM_NULL);
        EXPECT_TRUE(static_cast<bool>(pParty->pCharacters[0].inventory.find(item.itemId)));
        shop_stock_test::leaveShelf(game);
    }
}

GAME_TEST(MM8Shops, ShelfBackgroundsStandWhereMM8DrawsThem) {
    // Shop shelf backgrounds were drawn 15 pixels too high, so every ware sank into its shelf.
    createClassProfileHero(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (auto [houseNumber, background] : {std::pair(1, "WEPNTABL"), std::pair(15, "ARMORY"), std::pair(29, "MAGSHELF"), std::pair(42, "MAGSHELF")}) {
        SCOPED_TRACE(houseNumber);
        enterShop(game, static_cast<HouseId>(houseNumber));
        shop_stock_test::openShelf(game, false);
        EXPECT_TRUE(quads.back().contains([&](const DrawnQuad &quad) {
            return ascii::noCaseEquals(quad.texture, background) && quad.position == Pointi(8, 23);
        }));
        shop_stock_test::leaveShelf(game);
    }
}

GAME_TEST(MM8Shops, LowerShelfWareSellsFromItsBottomPixelRow) {
    // A lower-shelf ware in an MM8 armor, magic or alchemy shop took no clicks on its bottom seven pixel rows.
    createClassProfileHero(game);
    const HouseId house = static_cast<HouseId>(29);
    enterShop(game, house);
    shop_stock_test::openShelf(game, false);
    auto &wares = pParty->standartItemsInShops[house];
    const int slot = lowerShelfWare(wares);
    ASSERT_GE(slot, 0);
    const ItemId item = wares[slot].itemId;
    const Recti ware = nativeShelfRect(HOUSE_TYPE_MAGIC_SHOP, slot, shop_ui_items_in_store[slot]);
    ASSERT_EQ(ware.y + ware.h, 352);
    ASSERT_LT(ware.y, 345);
    pParty->pCharacters[0].inventory.clear();
    pParty->SetGold(1000000);
    auto stock = tapes.custom([&] { return wares[slot].itemId; });
    auto carried = tapes.totalItemCount(item);
    auto gold = tapes.gold();
    test.startTaping();
    clickItem(game, {ware.center().x, 351});
    EXPECT_EQ(stock, tape(item, ITEM_NULL));
    EXPECT_EQ(carried.delta(), 1);
    EXPECT_LT(gold.delta(), 0);
}

GAME_TEST(MM8Shops, LowerShelfWareShowsItsPopupFromItsBottomPixelRow) {
    // A right click on the bottom seven pixel rows of a lower-shelf ware in an MM8 magic shop showed no item popup.
    createClassProfileHero(game);
    const HouseId house = static_cast<HouseId>(29);
    enterShop(game, house);
    shop_stock_test::openShelf(game, false);
    auto &wares = pParty->standartItemsInShops[house];
    const int slot = lowerShelfWare(wares);
    ASSERT_GE(slot, 0);
    const std::string name = wares[slot].GetIdentifiedName();
    const Recti ware = nativeShelfRect(HOUSE_TYPE_MAGIC_SHOP, slot, shop_ui_items_in_store[slot]);
    ASSERT_EQ(ware.y + ware.h, 352);
    ASSERT_LT(ware.y, 345);
    const Pointi point(ware.center().x, 351);
    auto lines = tapes.titleLines();
    test.startTaping();
    game.moveMouse(point);
    game.tick();
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
    const auto popup = lines.map([&](const AccessibleVector<DrawnLine> &frame) {
        return frame.contains([&](const DrawnLine &line) { return line.text == name; });
    });
    EXPECT_EQ(popup.unique(), tape(false, true, false));
}

struct ShopVenue {
    std::string_view map;
    int event;
    int house;
    HouseType type;
    int guardBit; // 0 = unguarded. Other values are original MM8 denial bits, not completion prerequisites.
    int admissionBit = 0; // The bit the door needs set, 0 = none.
};
static constexpr std::array<ShopVenue, 28> shopVenues = {{
    {"out01.odm", 171, 1, HOUSE_TYPE_WEAPON_SHOP, 0},
    {"out01.odm", 173, 15, HOUSE_TYPE_ARMOR_SHOP, 0},
    {"out01.odm", 175, 29, HOUSE_TYPE_MAGIC_SHOP, 0},
    {"out01.odm", 177, 42, HOUSE_TYPE_ALCHEMY_SHOP, 0},
    {"out02.odm", 171, 2, HOUSE_TYPE_WEAPON_SHOP, 57},
    {"out02.odm", 173, 16, HOUSE_TYPE_ARMOR_SHOP, 57},
    {"out02.odm", 175, 30, HOUSE_TYPE_MAGIC_SHOP, 57},
    {"out02.odm", 195, 36, HOUSE_TYPE_MAGIC_SHOP, 57},
    {"out02.odm", 177, 43, HOUSE_TYPE_ALCHEMY_SHOP, 57},
    {"out03.odm", 171, 3, HOUSE_TYPE_WEAPON_SHOP, 0},
    {"out03.odm", 173, 17, HOUSE_TYPE_ARMOR_SHOP, 0},
    {"out03.odm", 175, 31, HOUSE_TYPE_MAGIC_SHOP, 0},
    {"out03.odm", 177, 44, HOUSE_TYPE_ALCHEMY_SHOP, 0},
    {"out05.odm", 171, 4, HOUSE_TYPE_WEAPON_SHOP, 22},
    {"out05.odm", 173, 18, HOUSE_TYPE_ARMOR_SHOP, 22},
    {"out05.odm", 175, 32, HOUSE_TYPE_MAGIC_SHOP, 22},
    {"out06.odm", 171, 5, HOUSE_TYPE_WEAPON_SHOP, 0},
    {"out06.odm", 173, 19, HOUSE_TYPE_ARMOR_SHOP, 0},
    {"out06.odm", 175, 33, HOUSE_TYPE_MAGIC_SHOP, 0},
    {"out06.odm", 177, 45, HOUSE_TYPE_ALCHEMY_SHOP, 0},
    {"out13.odm", 171, 7, HOUSE_TYPE_WEAPON_SHOP, 0},
    {"out13.odm", 173, 21, HOUSE_TYPE_ARMOR_SHOP, 0},
    {"out13.odm", 175, 35, HOUSE_TYPE_MAGIC_SHOP, 0},
    {"out13.odm", 177, 46, HOUSE_TYPE_ALCHEMY_SHOP, 0},
    // Balthazar Lair's shop doors open the wrecked house below instead until the Minotaur quest bit is set.
    {"d24.blv", 464, 6, HOUSE_TYPE_WEAPON_SHOP, 0, 23},
    {"d24.blv", 466, 20, HOUSE_TYPE_ARMOR_SHOP, 0, 23},
    {"d24.blv", 468, 34, HOUSE_TYPE_MAGIC_SHOP, 0, 23},
    {"d24.blv", 470, 47, HOUSE_TYPE_ALCHEMY_SHOP, 0, 23},
}};
static constexpr int wreckedLairHouse = 405;

static void admitParty(const ShopVenue &venue) {
    // Puts the door's quest bits where the door lets the party in.
    if (venue.guardBit)
        pParty->_questBits.reset(static_cast<QuestBit>(venue.guardBit));
    if (venue.admissionBit)
        pParty->_questBits.set(static_cast<QuestBit>(venue.admissionBit));
}

static bool tryIndoorDoor(EngineController &game, const ShopVenue &venue, HouseId house) {
    // Stands in front of each face carrying the venue's event and presses Space, or clicks it, until the house opens.
    game.goToGame();
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(venue.map))
        game.teleportTo(pMapTable->GetMapInfo(venue.map), {-4458, -1472, -3007}, 180);
    const auto opened = [house] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t index = 0; index < pIndoor->faces.size(); ++index) {
        const BLVFace face = pIndoor->faces[index];
        if (face.eventId != venue.event || !face.Clickable() || face.attributes & FACE_EVENT_IS_HINT ||
            !engine->_localEventMap.isInteractive(venue.event) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float bottom = center.z;
        for (int vertex : face.vertexIds)
            bottom = std::min(bottom, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, bottom + 1);
            int sector = pIndoor->GetSector(stand);
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
            if (!sector || floorFace < 0 || floor == -30000)
                continue;
            stand.z = floor + 1;
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (opened())
                    return true;
                game.goToGame();
                try {
                    game.pointMouseAtFace(index);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // The face is hidden from this spot, the next one may see it.
                }
                if (opened())
                    return true;
                game.goToGame();
            }
        }
    }
    return false;
}

static void enterIndoorShopDoor(EngineController &game, const ShopVenue &venue) {
    if (!tryIndoorDoor(game, venue, static_cast<HouseId>(venue.house)))
        FAIL() << "No " << venue.map << " event " << venue.event << " door opened house " << venue.house;
}

static int originalShopSlots(HouseType type) {
    switch (type) {
    case HOUSE_TYPE_WEAPON_SHOP: return 6;
    case HOUSE_TYPE_ARMOR_SHOP: return 8;
    case HOUSE_TYPE_MAGIC_SHOP:
    case HOUSE_TYPE_ALCHEMY_SHOP: return 12;
    default: throw Exception("Unexpected shop type in authored venue fixture");
    }
}

static void enterAuthoredShopVenue(EngineController &game, const ShopVenue &venue) {
    if (venue.map.ends_with(".blv"))
        ASSERT_NO_FATAL_FAILURE(enterIndoorShopDoor(game, venue));
    else
        pack_test::enterOutdoorHouse(game, venue.map, static_cast<HouseId>(venue.house), venue.event);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(venue.house));
    ASSERT_EQ(houseTable[static_cast<HouseId>(venue.house)].uType, venue.type);
}

GAME_TEST(MM8Shops, EveryAuthoredVenueOpensBothNativeStockBanksAndTheLairShopsOnlyOnceTheLairIsDrained) {
    // Every MM8 shop door opens both stock banks, and Balthazar Lair's shop doors open no shop until the Minotaur
    // quest has drained the lair. Explicit door placement/open hours/clear denial bits are fixtures, not campaign
    // acquisition claims.
    createClassProfileHero(game);
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    const bool oldNoActors = engine->config->debug.NoActors.value();
    ScopeGuard restoreDebug([&] {
        engine->config->debug.NoDamage.setValue(oldNoDamage);
        engine->config->debug.NoActors.setValue(oldNoActors);
    });
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    const auto lairDoorHouse = [](int house) {
        return house == wreckedLairHouse || std::ranges::any_of(shopVenues, [house](const ShopVenue &venue) {
            return venue.admissionBit && venue.house == house;
        });
    };
    auto houseTape = tapes.custom([] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse ? std::to_underlying(window_SpeakInHouse->houseId()) : 0;
    });

    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(23)]);
    int flooded = 0;
    test.startTaping();
    for (const ShopVenue &venue : shopVenues) {
        if (!venue.admissionBit)
            continue;
        SCOPED_TRACE(fmt::format("flooded map={}, event={}, house={}", venue.map, venue.event, venue.house));
        flooded += tryIndoorDoor(game, venue, static_cast<HouseId>(wreckedLairHouse));
    }
    game.goToGame();
    test.stopTaping();
    const size_t floodedFrames = houseTape.size();

    for (const ShopVenue &venue : shopVenues) {
        SCOPED_TRACE(fmt::format("map={}, event={}, house={}", venue.map, venue.event, venue.house));
        const HouseId house = static_cast<HouseId>(venue.house);
        const QuestBit bit = static_cast<QuestBit>(venue.guardBit);
        const bool previousBit = venue.guardBit && pParty->_questBits[bit];
        ScopeGuard restoreBit([&] { if (venue.guardBit) pParty->_questBits.set(bit, previousBit); });
        admitParty(venue);
        pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) + Duration::fromHours(9);
        if (venue.admissionBit)
            test.startTaping();
        ScopeGuard endTaping([&] { if (venue.admissionBit) test.stopTaping(); });
        for (bool special : {false, true}) {
            enterAuthoredShopVenue(game, venue);
            game.pressGuiButton(special ? "HouseDialogue_Option1" : "HouseDialogue_Option0");
            game.tick();
            const auto &stock = special ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
            for (int slot = 0; slot < originalShopSlots(venue.type); ++slot) {
                SCOPED_TRACE(fmt::format("special={}, slot={}", special, slot));
                ASSERT_NE(stock[slot].itemId, ITEM_NULL);
                ASSERT_TRUE(stock[slot].mm8RawRecord.has_value());
                ASSERT_NE(shop_ui_items_in_store[slot], nullptr);
                if (venue.type == HOUSE_TYPE_ALCHEMY_SHOP && slot < 6) {
                    if (special) {
                        EXPECT_GE(std::to_underlying(stock[slot].itemId), 700);
                        EXPECT_LE(std::to_underlying(stock[slot].itemId), 731);
                    } else {
                        EXPECT_EQ(stock[slot].itemId, ITEM_POTION_BOTTLE);
                    }
                    EXPECT_FALSE(stock[slot].IsIdentified()); // Native fixed top rows skip Identify.
                } else {
                    EXPECT_TRUE(stock[slot].IsIdentified());
                    if (venue.type == HOUSE_TYPE_ALCHEMY_SHOP)
                        EXPECT_EQ(stock[slot].type(), special ? ITEM_TYPE_POTION : ITEM_TYPE_REAGENT);
                }
            }
            // Do not assert unused tail slots null: retained physical owner bytes must survive untouched.
            if (venue.guardBit)
                EXPECT_FALSE(pParty->_questBits[bit]);
            game.goToGame(); // Reentry through real input also exercises persistence before the special-bank selection.
        }
    }

    const AccessibleVector<int> whileFlooded(houseTape.begin(), houseTape.begin() + floodedFrames);
    const AccessibleVector<int> onceDrained(houseTape.begin() + floodedFrames, houseTape.end());
    EXPECT_FALSE(whileFlooded.containsAny(6, 20, 34, 47));
    EXPECT_EQ(whileFlooded.filter(lairDoorHouse), AccessibleVector<int>(flooded, wreckedLairHouse));
    EXPECT_EQ(onceDrained.filter(lairDoorHouse), tape(6, 6, 20, 20, 34, 34, 47, 47));
    testing::Test::RecordProperty("flooded_lair_doors_opening_the_wrecked_house", flooded);
}

static void venueService(EngineController &game, const ShopVenue &venue, DialogueId service) {
    // Opens a service of the venue's Display Inventory menu.
    ASSERT_NO_FATAL_FAILURE(enterAuthoredShopVenue(game, venue));
    pack_test::pressHouseDialogue(game, DIALOGUE_SHOP_DISPLAY_EQUIPMENT);
    pack_test::pressHouseDialogue(game, service);
}

GAME_TEST(MM8Shops, ControlClickOnAShelfAtEveryVenueBuysAtTheFullPriceBecauseNoMM8CharacterCanSteal) {
    // No MM8 class can learn Stealing, so a Ctrl-click on any shop's shelf is a plain purchase that can't get the party
    // fined, banned or shunned.
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(hero.CanSteal());
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    const bool oldNoActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(oldNoDamage);
        engine->config->debug.NoActors.setValue(oldNoActors);
    });
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (const ShopVenue &venue : shopVenues) {
        SCOPED_TRACE(fmt::format("map={}, event={}, house={}", venue.map, venue.event, venue.house));
        const HouseId house = static_cast<HouseId>(venue.house);
        hero.inventory.clear();
        admitParty(venue);
        ASSERT_NO_FATAL_FAILURE(enterAuthoredShopVenue(game, venue));
        currentLocationInfo().reputation = 0; // A theft would move it.
        ASSERT_NO_FATAL_FAILURE(shop_stock_test::openShelf(game, false));
        const Item &item = pParty->standartItemsInShops[house][0];
        ASSERT_NE(item.itemId, ITEM_NULL);
        ASSERT_NE(shop_ui_items_in_store[0], nullptr);
        const ItemId id = item.itemId;
        const Pointi point = shelfPixel(venue.type, 0, shop_ui_items_in_store[0]);
        const int price = PriceCalculator::itemBuyingPriceForPlayer(&hero, item.GetValue(), houseTable[house].fPriceMultiplier);
        pParty->SetGold(price - 1);
        auto goldTape = tapes.gold();
        auto shelfTape = tapes.custom([house] { return pParty->standartItemsInShops[house][0].itemId; });
        auto packTape = tapes.custom([] {
            std::vector<std::pair<ItemId, bool>> result;
            for (auto entry : pParty->pCharacters[0].inventory.entries())
                result.emplace_back(entry->itemId, entry->IsStolen());
            return result;
        });
        auto reputationTape = tapes.reputation();
        auto fineTape = tapes.custom([] { return pParty->uFine; });
        auto banTape = tapes.custom([house] { return pParty->PartyTimes.shopBanTimes[house]; });
        auto statusTape = tapes.statusBar();
        test.startTaping();
        controlClickItem(game, point);
        pParty->SetGold(price);
        controlClickItem(game, point);
        test.stopTaping();
        EXPECT_EQ(goldTape, tape(price - 1, price, 0));
        EXPECT_EQ(shelfTape, tape(id, ITEM_NULL));
        EXPECT_EQ(packTape, tape(std::vector<std::pair<ItemId, bool>>(), std::vector<std::pair<ItemId, bool>>{{id, false}}));
        EXPECT_EQ(reputationTape, tape(0));
        EXPECT_EQ(fineTape, tape(0));
        EXPECT_EQ(banTape, tape(banTape.front()));
        EXPECT_CONTAINS(statusTape, std::string(localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD)));
    }
}

GAME_TEST(MM8Shops, EveryVenueSellsBuysBackIdentifiesAndRepairs) {
    // Every MM8 weapon, armor, magic and alchemy shop sells from its special shelf, buys the item back and identifies an
    // item of its kind, and every one but the alchemists repairs one.
    namespace s = shop_service_test;
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    const bool oldNoActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(oldNoDamage);
        engine->config->debug.NoActors.setValue(oldNoActors);
    });
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (const ShopVenue &venue : shopVenues) {
        SCOPED_TRACE(fmt::format("map={}, event={}, house={}", venue.map, venue.event, venue.house));
        const HouseId house = static_cast<HouseId>(venue.house);
        const bool alchemist = venue.type == HOUSE_TYPE_ALCHEMY_SHOP;
        const int ownKind = venue.type == HOUSE_TYPE_WEAPON_SHOP ? 1 : venue.type == HOUSE_TYPE_ARMOR_SHOP ? 84 :
            venue.type == HOUSE_TYPE_MAGIC_SHOP ? 137 : 200; // Sword, leather armor, ring and reagent.
        const int slot = venue.type == HOUSE_TYPE_WEAPON_SHOP ? 0 : venue.type == HOUSE_TYPE_ARMOR_SHOP ? 4 : 6; // The lower row, where the shelf has two.
        hero.inventory.clear();
        const auto own = mm8::addItemById(&hero.inventory, static_cast<ItemId>(ownKind));
        ASSERT_TRUE(own);
        if (!alchemist)
            own->SetBroken();
        admitParty(venue);
        ASSERT_NO_FATAL_FAILURE(enterAuthoredShopVenue(game, venue));
        ASSERT_NO_FATAL_FAILURE(shop_stock_test::openShelf(game, true));
        const Item &item = pParty->specialItemsInShops[house][slot];
        ASSERT_NE(item.itemId, ITEM_NULL);
        ASSERT_NE(shop_ui_items_in_store[slot], nullptr);
        const int bought = std::to_underlying(item.itemId);
        const float multiplier = houseTable[house].fPriceMultiplier;
        const int price = PriceCalculator::itemBuyingPriceForPlayer(&hero, item.GetValue(), multiplier);
        pParty->SetGold(1000000);
        auto goldTape = tapes.gold();
        auto packTape = tapes.custom(s::pack);
        auto shelfTape = tapes.custom([house, slot] { return pParty->specialItemsInShops[house][slot].itemId; });
        test.startTaping();
        clickItem(game, shelfPixel(venue.type, slot, shop_ui_items_in_store[slot]));
        InventoryEntry purchased;
        for (auto entry : hero.inventory.entries())
            if (entry.index() != own.index())
                purchased = entry;
        ASSERT_TRUE(purchased);
        const int sale = PriceCalculator::itemSellingPriceForPlayer(&hero, *purchased, multiplier);
        ASSERT_NO_FATAL_FAILURE(venueService(game, venue, DIALOGUE_SHOP_SELL));
        clickItem(game, itemPixel(purchased));
        const int identification = PriceCalculator::itemIdentificationPriceForPlayer(&hero, multiplier);
        ASSERT_NO_FATAL_FAILURE(venueService(game, venue, DIALOGUE_SHOP_IDENTIFY));
        clickItem(game, itemPixel(own));
        int repair = 0;
        if (!alchemist) {
            repair = PriceCalculator::itemRepairPriceForPlayer(&hero, own->GetValue(), multiplier);
            ASSERT_NO_FATAL_FAILURE(venueService(game, venue, DIALOGUE_SHOP_REPAIR));
            clickItem(game, itemPixel(own));
        }
        test.stopTaping();

        const s::PackRow unserved(ownKind, false, !alchemist);
        std::vector<s::PackRow> withPurchase = {unserved, {bought, true, false}};
        std::ranges::sort(withPurchase);
        const int purse = 1000000;
        AccessibleVector<int> gold = {purse, purse - price, purse - price + sale, purse - price + sale - identification};
        AccessibleVector<std::vector<s::PackRow>> packs = {{unserved}, withPurchase, {unserved}, {{ownKind, true, !alchemist}}};
        if (!alchemist) {
            gold.push_back(purse - price + sale - identification - repair);
            packs.push_back({{ownKind, true, false}});
        }
        EXPECT_EQ(goldTape, gold);
        EXPECT_EQ(packTape, packs);
        EXPECT_EQ(shelfTape, tape(static_cast<ItemId>(bought), ITEM_NULL));
    }
}

GAME_TEST(MM8Shops, DISABLED_ArtifactServiceCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    if (const char *path = std::getenv("MM8_SHOP_CURSOR_CAPTURE_PATH")) {
        ASSERT_TRUE(isOffscreenCapturePath(path));
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        ASSERT_NO_FATAL_FAILURE(shop_stock_test::checkPurchase(game, static_cast<HouseId>(1), true, 0, true, [&] {
            writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
        }));
        return;
    }
    const char *stem = std::getenv("MM8_SHOP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    checkArtifactServices(game, capture);
    for (int number : {15, 42}) {
        enterShop(game, static_cast<HouseId>(number));
        game.pressGuiButton("HouseDialogue_Option1");
        game.tick();
        game.moveMouse({460, 345});
        game.tick();
        capture(number == 15 ? "armor-special" : "alchemy-special");
    }
}

static int retainedClubServiceCost() {
    const float multiplier = houseTable[static_cast<HouseId>(29)].fPriceMultiplier;
    int cost = 0;
    for (int number : {76, 77}) {
        Item item(static_cast<ItemId>(number));
        cost += std::max(1, static_cast<int>(multiplier * 50));
        cost += std::max(1, static_cast<int>(item.GetValue() / (6.0f - multiplier)));
    }
    return cost;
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
    for (int number : {76, 77}) {
        const auto club = hero.inventory.find(static_cast<ItemId>(number));
        ASSERT_TRUE(club);
        EXPECT_EQ(club->IsIdentified(), sold);
        EXPECT_EQ(club->IsBroken(), !sold);
        const auto record = captureMM8WorldItem(*club, mm8::liveInventoryContext());
        EXPECT_EQ(record.rawDword(MM8ItemDword::FLAGS), sold ? 0x80000005u : 0x80000006u);
        EXPECT_EQ(record.rawByte(MM8ItemByte::PADDING), 0xD6);
    }
    EXPECT_EQ(pParty->GetGold(), sold ? 10761 - retainedClubServiceCost() : 7333);
}

GAME_TEST(MM8ShopProfile, DISABLED_WriteProfile) {
    // Ordinary repair input for explicit artifact/funds fixtures survives a native Save-menu transaction.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    engine->config->gameplay.FixMM8ArtifactShopServices.setValue(true);
    createClassProfileHero(game);
    prepareProfileShopStock(game);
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
    for (int number : {76, 77}) {
        Item club;
        mm8::setItemIdIntoNull(&club, static_cast<ItemId>(number), 0x80000006u);
        club.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD6);
        ASSERT_TRUE(hero.inventory.tryAdd(club)); // Physical source fixture saved before any Club service.
    }
    expectRetainedShopItems(false);
    expectProfileStockBoundaries();
    game.goToGame();
    const auto stock = liveShopStockReceipt();
    saveClassProfile(game, true);
    EXPECT_EQ(savedShopStockReceipt("save000.mm8"), stock);
    EXPECT_EQ(liveShopStockReceipt(), stock);
    expectProfileStockBoundaries();
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ShopProfile, DISABLED_ContinueProfile) {
    // Fresh normal menu loading preserves repaired artifacts and permits exactly one subsequent sale.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMM8ArtifactShopServices.value());
    const auto stock = savedShopStockReceipt("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(liveShopStockReceipt(), stock);
    expectProfileStockBoundaries();
    expectRetainedShopItems(false);
    auto &hero = pParty->pCharacters[0];
    // Both restored Club definitions must reach paid native services even with the combat alias enabled.
    engine->config->gameplay.TreatClubAsMace.setValue(true);
    for (int action : {1, 2}) {
        inventoryService(game, static_cast<HouseId>(29), action);
        currentLocationInfo().reputation = 0;
        for (int number : {76, 77}) {
            const auto club = hero.inventory.find(static_cast<ItemId>(number));
            ASSERT_TRUE(club);
            clickItem(game, itemPixel(club));
            EXPECT_TRUE(club->IsIdentified());
            EXPECT_EQ(club->IsBroken(), action == 1);
        }
    }
    inventoryService(game, static_cast<HouseId>(1), 0);
    const auto entry = hero.inventory.find(static_cast<ItemId>(538));
    ASSERT_TRUE(static_cast<bool>(entry));
    const Pointi point = itemPixel(entry);
    clickItem(game, point);
    expectRetainedShopItems(true);
    clickItem(game, point);
    expectRetainedShopItems(true);
    EXPECT_EQ(liveShopStockReceipt(), stock);
    expectProfileStockBoundaries();
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    EXPECT_EQ(savedShopStockReceipt("quicksave0.mm8"), stock);
    EXPECT_EQ(liveShopStockReceipt(), stock);
    expectProfileStockBoundaries();
}

GAME_TEST(MM8ShopProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process observes the retained result without rewriting a primary or backup slot.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMM8ArtifactShopServices.value());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto stock = savedShopStockReceipt("quicksave0.mm8");
    EXPECT_EQ(savedShopStockReceipt("save000.mm8"), stock);
    loadClassProfile(game, "quicksave0.mm8");
    EXPECT_EQ(liveShopStockReceipt(), stock);
    expectProfileStockBoundaries();
    expectRetainedShopItems(true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8Shops, VendorRefreshRegeneratesBothBanksOnlyAtEnabledEntryAndPreservesPurchasesWithinTheVisit) {
    MM8VendorRefreshFlags flags;
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    for (int number : {1, 15, 29, 42}) {
        SCOPED_TRACE(number);
        flags.setEnabled(false);
        const HouseId house = static_cast<HouseId>(number);
        enterShop(game, house);
        shop_stock_test::openShelf(game, false);
        shop_stock_test::leaveShelf(game);
        auto &standard = pParty->standartItemsInShops[house];
        auto &special = pParty->specialItemsInShops[house];
        const HouseType type = houseTable[house].uType;
        const int count = shop_stock_test::slotCount(type);
        constexpr int marker = 1234567;
        for (int slot = 0; slot < 12; ++slot) {
            if (slot >= count) {
                standard[slot] = standard[0];
                special[slot] = special[0];
            }
            standard[slot].numCharges = marker;
            special[slot].numCharges = marker;
        }
        const auto standardBefore = shop_stock_test::bankBytes(standard);
        const auto specialBefore = shop_stock_test::bankBytes(special);
        const Time oldDeadline = pParty->GetPlayingTime() + Duration::fromDays(365);
        pParty->PartyTimes.shopNextRefreshTime[house] = oldDeadline;
        game.goToGame();
        enterShop(game, house); // MM8 off, foreign MM7 flag on: neither bank may refresh.
        EXPECT_EQ(shop_stock_test::bankBytes(standard), standardBefore);
        EXPECT_EQ(shop_stock_test::bankBytes(special), specialBefore);
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], oldDeadline);
        game.goToGame();
        flags.setEnabled(true);
        enterShop(game, house);
        const Time deadline = pParty->GetPlayingTime() + Duration::fromDays(houseTable[house].generation_interval_days);
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
        for (int slot = 0; slot < count; ++slot) {
            EXPECT_NE(standard[slot].itemId, ITEM_NULL);
            EXPECT_NE(special[slot].itemId, ITEM_NULL);
            EXPECT_NE(standard[slot].numCharges, marker);
            EXPECT_NE(special[slot].numCharges, marker);
        }
        const auto refreshedStandard = shop_stock_test::bankBytes(standard);
        const auto refreshedSpecial = shop_stock_test::bankBytes(special);
        for (int slot = count; slot < 12; ++slot) {
            EXPECT_EQ(refreshedStandard[slot], standardBefore[slot]);
            EXPECT_EQ(refreshedSpecial[slot], specialBefore[slot]);
        }
        for (bool tab : {true, false, true, false}) {
            shop_stock_test::openShelf(game, tab);
            EXPECT_EQ(shop_stock_test::bankBytes(standard), refreshedStandard);
            EXPECT_EQ(shop_stock_test::bankBytes(special), refreshedSpecial);
            EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
            shop_stock_test::leaveShelf(game);
        }
        hero.inventory.clear(); // Explicit empty-pack/funds fixture, native stock remains generated.
        pParty->SetGold(100000);
        shop_stock_test::openShelf(game, false);
        ASSERT_NE(shop_ui_items_in_store[0], nullptr);
        const Pointi point = shelfPixel(type, 0, shop_ui_items_in_store[0]);
        clickItem(game, point);
        ASSERT_EQ(standard[0].itemId, ITEM_NULL);
        const auto boughtInventory = shop_stock_test::inventoryBytes(hero);
        const auto paid = pParty->GetGold();
        ASSERT_LT(paid, 100000);
        shop_stock_test::leaveShelf(game);
        shop_stock_test::openShelf(game, true);
        EXPECT_EQ(standard[0].itemId, ITEM_NULL);
        EXPECT_EQ(shop_stock_test::bankBytes(special), refreshedSpecial);
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
        game.goToGame();
        enterShop(game, house);
        EXPECT_NE(standard[0].itemId, ITEM_NULL); // A new enabled visit replenishes the bought slot.
        EXPECT_EQ(shop_stock_test::inventoryBytes(hero), boughtInventory);
        EXPECT_EQ(pParty->GetGold(), paid);
    }
}


GAME_TEST(MM8Shops, IncapacitatedFifthOwnerItemPopupRetainsNativeOffAndConsciousSkillPaths) {
    struct Case { bool conscious; bool fixed; };
    for (bool shop : {false, true}) {
        for (Case c : {Case{false, true}, Case{true, true}, Case{false, false}}) {
            SCOPED_TRACE(fmt::format("shop={} conscious={} fixed={}", shop, c.conscious, c.fixed));
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
            engine->config->debug.NoDamage.setValue(true);
            engine->config->gameplay.FixIncapacitatedSkillIdentify.setValue(c.fixed);
            // Declared retained occupancy, skills and item source fixtures isolate the popup consumer.
            // This does not claim recruitment, skill acquisition or an in-combat knockout.
            pack_test::setOrder(std::array<size_t, 5>{0, 1, 2, 3, 4}, 0);
            auto &body = pParty->pCharacters.rosterAt(4);
            body.conditions.resetAll();
            body.health = body.GetMaxHealth();
            body.inventory.clear();
            body.setSkillValue(SKILL_ITEM_ID, CombinedSkillValue(1, MASTERY_GRANDMASTER));
            body.setSkillValue(SKILL_REPAIR, CombinedSkillValue(1, MASTERY_GRANDMASTER));
            const ItemId id = static_cast<ItemId>(7);
            ASSERT_GT(pItemTable->items[id].identifyAndRepairDifficulty, 0);
            auto entry = mm8::addItemById(&body.inventory, id);
            ASSERT_TRUE(entry);
            entry->flags &= ~ITEM_IDENTIFIED;
            entry->SetBroken();
            ASSERT_TRUE(body.CanIdentify(*entry));
            ASSERT_TRUE(body.CanRepair(*entry));
            if (shop) {
                ASSERT_NO_FATAL_FAILURE(inventoryService(game, static_cast<HouseId>(1), 0));
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
                game.tick();
            } else {
                game.goToInventory(4);
            }
            ASSERT_EQ(pParty->activeCharacterIndex(), 4);
            if (!c.conscious) {
                body.health = 0;
                body.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
            }
            ASSERT_EQ(body.CanAct(), c.conscious);
            const int gold = pParty->GetGold();
            const auto count = body.inventory.size();
            Item expected = *entry;
            if (c.conscious || (shop && !c.fixed)) {
                expected.SetIdentified();
                expected.SetRepaired();
            }
            auto messages = tapes.messageBoxes();
            test.startTaping();
            const Pointi point = itemPixel(entry);
            game.moveMouse(point);
            game.tick();
            game.pressButton(BUTTON_RIGHT, point);
            game.tick(2);
            ASSERT_EQ(pParty->activeCharacterIndex(), 4); // Inspect the incapacitated retained owner, never an automatic substitute.
            const auto &context = engine->_mm8SessionResources->view().inventory;
            const auto actual = captureMM8WorldItem(*entry, context);
            const auto wanted = captureMM8WorldItem(expected, context);
            for (size_t byte = 0; byte < actual.bytes().size(); ++byte)
                EXPECT_EQ(actual.bytes()[byte], wanted.bytes()[byte]) << byte;
            if (!shop && !c.conscious) {
                // Inventory's earlier native refusal is independent of the personal shop-popup correction.
                EXPECT_CONTAINS(messages.flatten(), localization->format(LSTR_S_IS_IN_NO_CONDITION_TO_S,
                    body.name, localization->str(LSTR_IDENTIFY_ITEMS)));
            }
            EXPECT_EQ(body.inventory.size(), count);
            EXPECT_EQ(pParty->GetGold(), gold); // Skill inspection never buys a paid shop service.
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            game.releaseButton(BUTTON_RIGHT, point);
            game.tick();
            EXPECT_EQ(body.conditions.has(CONDITION_UNCONSCIOUS), !c.conscious);
            test.stopTaping();
        }
    }
}

GAME_TEST(MM8Shops, DisplayInventoryPicksUpAnUnconsciousMembersItem) {
    // A shop's Display Inventory screen ignored clicks on the items of an unconscious member.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_dead_display_inventory");
    const std::string initial = option ? option->string() : "";
    MM_AT_SCOPE_EXIT(if (option) option->setString(initial));
    constexpr ItemId dagger = static_cast<ItemId>(529);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        if (option)
            option->setString(fixed ? "true" : "false");
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        pack_test::setOrder(std::array<size_t, 2>{0, 1}, 0);
        auto &body = pParty->pCharacters[1];
        const auto entry = mm8::addItemById(&body.inventory, dagger, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(entry);
        const Pointi point = itemPixel(entry);
        ASSERT_NO_FATAL_FAILURE(enterShop(game, static_cast<HouseId>(1)));
        game.pressGuiButton("HouseDialogue_Option2");
        game.tick();
        ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_DISPLAY_EQUIPMENT);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 1);
        body.health = 0;
        body.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto sounds = tapes.sounds();
        test.startTaping();
        clickItem(game, point);
        test.stopTaping();
        ASSERT_EQ(pParty->activeCharacterIndex(), 1);
        EXPECT_EQ(held, fixed ? tape(ITEM_NULL, dagger) : tape(ITEM_NULL));
        if (fixed)
            EXPECT_MISSES(sounds.flatten(), SOUND_error);
        else
            EXPECT_CONTAINS(sounds.flatten(), SOUND_error);
        EXPECT_TRUE(body.conditions.has(CONDITION_UNCONSCIOUS));
    }
}

GAME_TEST(MM8ItemTint, DISABLED_RepairTintCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_ITEM_TINT_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string correctedPath(path);
    const std::string nativePath = correctedPath.substr(0, correctedPath.size() - 4) + "-native.png";
    ASSERT_TRUE(isOffscreenCapturePath(nativePath.c_str()));
    const bool oldFix = engine->config->gameplay.FixMM8BrokenItemTint.value();
    const bool oldHighlight = engine->config->gameplay.ShowUndentifiedItem.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8BrokenItemTint.setValue(oldFix);
        engine->config->gameplay.ShowUndentifiedItem.setValue(oldHighlight));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    // Declared regular native weapon, broken/unidentified flags and physical record0, not a purchased item.
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(1), std::to_underlying(ITEM_BROKEN)));
    InventoryEntry entry = hero.inventory.find(static_cast<ItemId>(1));
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.index(), 0);
    ASSERT_TRUE(entry->IsBroken());
    ASSERT_FALSE(entry->IsIdentified());
    ASSERT_NO_FATAL_FAILURE(inventoryService(game, static_cast<HouseId>(1), 2)); // Actual display-equipment -> Repair.
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    engine->config->gameplay.ShowUndentifiedItem.setValue(false); // Native house highlighting does not depend on this option.
    GraphicsImage *icon = assets->getIcon(entry->GetIconName());
    ASSERT_NE(icon, nullptr);
    const auto &pixels = icon->rgba();
    Pointi opaque(-1, -1);
    // Pick a real native pixel safely inside an opaque patch. No generated replacement art or expected output
    // texture is injected; the renderer's red/green tint must supply its two zeroed channels.
    for (int y = 1; y + 1 < pixels.height() && opaque.x < 0; ++y)
        for (int x = 1; x + 1 < pixels.width() && opaque.x < 0; ++x) {
            bool solid = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const Color value = pixels[Pointi(x + dx, y + dy)];
                    solid &= value.a == 255 && value.r > 32 && value.g > 32;
                }
            if (solid)
                opaque = {x, y};
        }
    ASSERT_GE(opaque.x, 0);
    const Pointi origin = mapFromInventoryGrid(entry.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) +
        Pointi(itemOffset(icon->width()), itemOffset(icon->height()));
    const Pointi sample = origin + opaque;
    ASSERT_TRUE(characterInventoryGridRect(GameTitle::MM8).contains(sample));
    const auto &context = engine->_mm8SessionResources->view().inventory;
    const std::string raw = shopStockItemBytes(captureMM8WorldItem(*entry, context));
    const auto gold = pParty->GetGold();
    const Time time = pParty->playing_time;
    game.moveMouse({460, 345}); // Keep the cursor away from the sampled opaque native-icon pixel.
    game.tick();
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8BrokenItemTint.setValue(fixed);
        const RgbaImage frame = drawOffscreenGameFrame(game, true);
        ASSERT_EQ(frame.size(), (Sizei{640, 480}));
        const Color value = frame[sample];
        EXPECT_EQ(value.b, 0);
        if (fixed) {
            EXPECT_GT(value.r, 0);
            EXPECT_EQ(value.g, 0);
        } else {
            EXPECT_EQ(value.r, 0);
            EXPECT_GT(value.g, 0);
        }
        writeOffscreenCapture((fixed ? correctedPath : nativePath).c_str(), frame);
        EXPECT_EQ(shopStockItemBytes(captureMM8WorldItem(*entry, context)), raw);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->playing_time, time);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_TRUE(entry->IsBroken());
        EXPECT_FALSE(entry->IsIdentified());
    }
}


GAME_TEST(MM8RelicRepair, ActualNativeShopRepairRestoresAdverseAttributesAndPreservesTheWholeItemAndResources) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_KNIGHT;
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(100);
    hero._statBonuses.fill(0);
    hero.sResWaterBase = 100;
    hero.sResWaterBonus = 0;
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    GameUI_ReloadPlayerPortraits(0, 0);
    const auto id = static_cast<ItemId>(523);
    const auto house = static_cast<HouseId>(1);
    const auto context = mm8::liveInventoryContext();
    int rows = 0;
    for (bool corrected : {false, true}) {
        engine->config->gameplay.FixMM8ArtifactShopServices.setValue(corrected);
        for (bool identified : {false, true}) {
            SCOPED_TRACE(fmt::format("corrected{} identified{}", corrected, identified));
            game.goToGame();
            hero.inventory.clear();
            Item item;
            mm8::setItemIdIntoNull(&item, id, 0x80000006u | (identified ? 1 : 0));
            item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xAB);
            item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
            const auto entry = hero.inventory.tryAdd(Pointi(0, 0), item);
            ASSERT_TRUE(entry);
            auto expected = captureMM8WorldItem(*entry, context);
            ASSERT_NO_FATAL_FAILURE(inventoryService(game, house, 2));
            currentLocationInfo().reputation = 0;
            const auto stock = liveShopStockReceipt();
            pParty->SetGold(100000);
            hero.health = hero.GetMaxHealth() - 13;
            hero.mana = 0;
            const int health = hero.health;
            const Time clock = pParty->GetPlayingTime();
            const int cost = std::max(1, static_cast<int>(entry->GetValue() / 4.5));
            ASSERT_NO_FATAL_FAILURE(clickItem(game, itemPixel(entry)));
            expected.setRawDword(MM8ItemDword::FLAGS, (expected.rawDword(MM8ItemDword::FLAGS) | 1u) & ~2u);
            EXPECT_EQ(captureMM8WorldItem(*entry, context), expected);
            EXPECT_EQ(pParty->GetGold(), 100000 - cost);
            EXPECT_EQ(pParty->GetPlayingTime(), clock);
            EXPECT_EQ(liveShopStockReceipt(), stock);
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, 0);
            game.goToGame();
            game.goToInventory(0);
            const Pointi point = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
            game.pressAndReleaseButton(BUTTON_LEFT, point);
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, id);
            game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
            expected.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(ITEM_SLOT_MAIN_HAND));
            EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(ITEM_SLOT_MAIN_HAND), context), expected);
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_PERSONALITY), -15);
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_RESIST_WATER), -50);
            EXPECT_EQ(hero.GetActualPersonality(), 85);
            EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_WATER), 50);
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, 0);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_relic_paid_repair_then_actual_equip_rows", rows);
}


GAME_TEST(MM8NativeClubShop, OriginalMiscClubsUseActualMagicShopServicesIndependentlyOfCombatSkillAlias) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    ItemId ring = ITEM_NULL;
    ItemId mace = ITEM_NULL;
    for (int number = 1; number < 500; ++number) {
        const auto id = static_cast<ItemId>(number);
        const auto &def = pItemTable->items[id];
        if (def.rarity != RARITY_COMMON)
            continue;
        if (ring == ITEM_NULL && def.type == ITEM_TYPE_RING)
            ring = id;
        if (mace == ITEM_NULL && def.type == ITEM_TYPE_SINGLE_HANDED && def.skill == SKILL_MACE)
            mace = id;
    }
    ASSERT_NE(ring, ITEM_NULL);
    ASSERT_NE(mace, ITEM_NULL);
    const auto context = mm8::liveInventoryContext();
    const auto house = static_cast<HouseId>(29);
    int rows = 0;
    for (bool treatAsMace : {false, true}) {
        engine->config->gameplay.TreatClubAsMace.setValue(treatAsMace);
        for (bool fixArtifacts : {false, true}) {
            engine->config->gameplay.FixMM8ArtifactShopServices.setValue(fixArtifacts);
            for (ItemId id : {static_cast<ItemId>(76), static_cast<ItemId>(77), ring, mace}) {
                const bool allowed = id != mace;
                for (int action = 0; action < 3; ++action) {
                    SCOPED_TRACE(fmt::format("native{} action{} treatAsMace{} fixArtifacts{}", std::to_underlying(id),
                        action, treatAsMace, fixArtifacts));
                    pParty->takeHoldingItem();
                    hero.inventory.clear();
                    Item item;
                    mm8::setItemIdIntoNull(&item, id, 0x80000004u | (action == 0 ? 1u : action == 2 ? 2u : 0u));
                    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD6);
                    item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
                    auto entry = hero.inventory.tryAdd(Pointi(0, 0), item);
                    ASSERT_TRUE(entry);
                    auto expected = captureMM8WorldItem(*entry, context);
                    ASSERT_NO_FATAL_FAILURE(inventoryService(game, house, action));
                    currentLocationInfo().reputation = 0;
                    const auto stock = liveShopStockReceipt();
                    const auto clock = pParty->GetPlayingTime();
                    const int gold = 100000;
                    pParty->SetGold(gold);
                    const float multiplier = houseTable[house].fPriceMultiplier;
                    const int value = entry->GetValue();
                    const int price = action == 0 ? std::max(1, static_cast<int>(value / (multiplier + 2.0))) :
                        action == 1 ? std::max(1, static_cast<int>(multiplier * 50)) :
                        std::max(1, static_cast<int>(value / (6.0f - multiplier)));
                    const ShopScreen screen = action == 0 ? SHOP_SCREEN_SELL : action == 1 ? SHOP_SCREEN_IDENTIFY : SHOP_SCREEN_REPAIR;
                    // Original skill parser falls through Club to Misc40, accepted by both native magic-shop gates.
                    EXPECT_EQ(hero.SelectPhrasesTransaction(entry.get(), HOUSE_TYPE_MAGIC_SHOP, house, screen),
                        allowed ? MERCHANT_PHRASE_PRICE : MERCHANT_PHRASE_INCOMPATIBLE_ITEM);
                    EXPECT_EQ(entry->canSellRepairIdentifyAt(house), allowed);
                    ASSERT_NO_FATAL_FAILURE(clickItem(game, itemPixel(entry)));
                    if (action == 0) {
                        EXPECT_EQ(static_cast<bool>(hero.inventory.find(id)), !allowed);
                        EXPECT_EQ(pParty->GetGold(), gold + (allowed ? price : 0));
                    } else {
                        ASSERT_TRUE(hero.inventory.find(id));
                        if (allowed) {
                            auto flags = expected.rawDword(MM8ItemDword::FLAGS) | 1u;
                            if (action == 2)
                                flags &= ~2u;
                            expected.setRawDword(MM8ItemDword::FLAGS, flags);
                        }
                        EXPECT_EQ(captureMM8WorldItem(*hero.inventory.find(id), context), expected);
                        EXPECT_EQ(pParty->GetGold(), gold - (allowed ? price : 0));
                    }
                    EXPECT_EQ(liveShopStockReceipt(), stock);
                    EXPECT_EQ(pParty->GetPlayingTime(), clock);
                    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 48);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_magic_shop_club_alias_service_rows", rows);
}

namespace shop_generation_trace {
class ModelRandom : public RandomEngine {
 public:
    explicit ModelRandom(bool last) : last(last) {}
    int random(int hi) override {
        EXPECT_GT(hi, 0);
        const int value = hi == 100 ? 99 : last ? hi - 1 : 0;
        script.emplace_back(hi, value);
        return value;
    }
    int peek(int hi) const override { return hi == 100 ? 99 : last ? hi - 1 : 0; }
    float randomFloat() override { ADD_FAILURE() << "Stock factory unexpectedly used floating RNG"; return 0; }
    void seed(int) override { ADD_FAILURE() << "Stock factory unexpectedly reseeded RNG"; }
    bool last;
    std::vector<std::pair<int, int>> script;
};
class ScriptRandom : public RandomEngine {
 public:
    explicit ScriptRandom(std::vector<std::pair<int, int>> script) : script(std::move(script)) {}
    int random(int hi) override {
        bounds.push_back(hi);
        const size_t i = index++;
        if (i >= script.size()) {
            ADD_FAILURE() << "Unexpected extra stock draw";
            return 0;
        }
        EXPECT_EQ(hi, script[i].first);
        EXPECT_GE(script[i].second, 0);
        EXPECT_LT(script[i].second, hi);
        return script[i].second;
    }
    int peek(int hi) const override { return index < script.size() ? script[index].second : 0; }
    float randomFloat() override { ADD_FAILURE() << "Stock callback unexpectedly used floating RNG"; return 0; }
    void seed(int) override { ADD_FAILURE() << "Stock callback unexpectedly reseeded RNG"; }
    size_t index = 0;
    std::vector<std::pair<int, int>> script;
    std::vector<int> bounds;
};
static std::pair<int, int> nativeSelection(int house, HouseType type, bool special, int slot, int choice) {
    const auto &exe = mm8::executable();
    if (type == HOUSE_TYPE_WEAPON_SHOP) {
        const uint32_t row = (special ? 0x5029CE : 0x50279A) + 10 * house;
        return {exe.i16(row), exe.i16(row + 2 + 2 * choice)};
    }
    if (type == HOUSE_TYPE_ARMOR_SHOP) {
        const uint32_t row = (special ? 0x502A64 : 0x502830) + 10 * (2 * house - 30 + (slot >= 4));
        return {exe.i16(row), exe.i16(row + 2 + 2 * choice)};
    }
    if (type == HOUSE_TYPE_MAGIC_SHOP)
        return {exe.i16((special ? 0x502B42 : 0x50290E) + 2 * house), 22};
    return {exe.i16((special ? 0x502B44 : 0x5028FA) + 2 * house), special ? 44 : 45};
}
static int checkAllNativeStockMetadata() {
    const auto &rules = mm8::serviceRules();
    int rows = 0;
    for (bool special : {false, true}) {
        const auto &stock = special ? rules.specialStock : rules.standardStock;
        for (int house = 1; house <= 14; ++house) {
            for (int choice = 0; choice < 4; ++choice) {
                const auto [level, kind] = nativeSelection(house, HOUSE_TYPE_WEAPON_SHOP, special, 0, choice);
                EXPECT_EQ(stock.weaponShops[house].level, level);
                EXPECT_EQ(stock.weaponShops[house].kinds[choice], kind);
            }
            ++rows;
        }
        for (int house = 15; house <= 28; ++house) {
            for (int row = 0; row < 2; ++row) {
                for (int choice = 0; choice < 4; ++choice) {
                    const auto [level, kind] = nativeSelection(house, HOUSE_TYPE_ARMOR_SHOP, special, row * 4, choice);
                    EXPECT_EQ(stock.armorShops[house][row].level, level);
                    EXPECT_EQ(stock.armorShops[house][row].kinds[choice], kind);
                }
                ++rows;
            }
        }
        for (int house = 29; house <= 41; ++house) {
            EXPECT_EQ(stock.magicShopLevels[house], nativeSelection(house, HOUSE_TYPE_MAGIC_SHOP, special, 0, 0).first);
            ++rows;
        }
        for (int house = 42; house <= 53; ++house) {
            EXPECT_EQ(stock.alchemistLevels[house], nativeSelection(house, HOUSE_TYPE_ALCHEMY_SHOP, special, 6, 0).first);
            ++rows;
        }
    }
    return rows;
}
static MM8ItemRecord seed(int bank, int slot) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::FLAGS, 0x80000000);
    result.setRawDword(MM8ItemDword::ENCHANTMENT, 0x11223344);
    result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 0x55667788);
    result.setRawDword(MM8ItemDword::CHARGES, 0x12345678);
    result.setRawByte(MM8ItemByte::OWNER, 13);
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 13 + slot);
    result.setRawByte(MM8ItemByte::PADDING, 0x80 + bank * 16 + slot);
    return result;
}
} // namespace shop_generation_trace

GAME_TEST(MM8Shops, NativeVenueCallbacksUseOriginalConfigurationDrawsCountsAndWholeStockOwners) {
    MM8VendorRefreshFlags refresh(false);
    createClassProfileHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(noDamage));
    engine->config->debug.NoDamage.setValue(true);
    const int metadataRows = shop_generation_trace::checkAllNativeStockMetadata();
    int venues = 0, banks = 0, records = 0, delegates = 0, kindDraws = 0, recipes = 0, clubReplacements = 0;
    for (const ShopVenue &venue : shopVenues) {
        SCOPED_TRACE(fmt::format("house={} type={}", venue.house, std::to_underlying(venue.type)));
        refresh.setEnabled(false);
        const HouseId house = static_cast<HouseId>(venue.house);
        const QuestBit bit = static_cast<QuestBit>(venue.guardBit);
        const bool previousBit = venue.guardBit && pParty->_questBits[bit];
        MM_AT_SCOPE_EXIT(if (venue.guardBit) pParty->_questBits.set(bit, previousBit));
        admitParty(venue);
        pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) + Duration::fromHours(9);
        ASSERT_NO_FATAL_FAILURE(enterAuthoredShopVenue(game, venue));
        auto *shop = dynamic_cast<GUIWindow_Shop *>(window_SpeakInHouse.get());
        ASSERT_NE(shop, nullptr);
        game.runGameRoutine([&] {
            const int count = mm8::executable().u8(0x5029D0 + std::to_underlying(venue.type));
            ASSERT_EQ(count, originalShopSlots(venue.type));
            for (int bank = 0; bank < 2; ++bank) {
                auto &stock = bank ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
                for (int slot = 0; slot < 12; ++slot)
                    applyMM8WorldItem(shop_generation_trace::seed(bank, slot), MM8InventoryContext({}), &stock[slot]);
            }
            pParty->InTheShopFlags[house] = true;
            const auto ledger = pParty->mm8GeneratedArtifacts;
            const auto before = liveShopStockReceipt();
            auto expected = before;
            std::vector<std::pair<int, int>> script;
            for (int bank = 0; bank < 2; ++bank) {
                for (int slot = 0; slot < count; ++slot) {
                    const bool special = bank != 0;
                    MM8ItemRecord record;
                    if (venue.type == HOUSE_TYPE_ALCHEMY_SHOP && slot < 6) {
                        // Native Reset retains only MAX/padding before the fixed NUMBER write. Top rows skip Identify.
                        record.setRawByte(MM8ItemByte::MAX_CHARGES, 13 + slot);
                        record.setRawByte(MM8ItemByte::PADDING, 0x80 + bank * 16 + slot);
                        if (special) {
                            const int value = slot % 2 ? 31 : 0;
                            script.emplace_back(32, value);
                            record.setRawDword(MM8ItemDword::NUMBER, 700 + value);
                            ++recipes;
                        } else {
                            record.setRawDword(MM8ItemDword::NUMBER, 220);
                        }
                    } else {
                        const int choice = (slot + bank * 2) % 4;
                        const auto [level, kind] = shop_generation_trace::nativeSelection(venue.house, venue.type, special, slot, choice);
                        ASSERT_GE(level, 1);
                        ASSERT_LE(level, 6);
                        if (venue.type == HOUSE_TYPE_WEAPON_SHOP || venue.type == HOUSE_TYPE_ARMOR_SHOP) {
                            script.emplace_back(4, choice);
                            ++kindDraws;
                        }
                        Item item;
                        shop_generation_trace::ModelRandom model(special);
                        {
                            ScopedRollback<RandomEngine *> restoreRandom(&grng, &model);
                            pItemTable->generateItem(static_cast<ItemTreasureLevel>(level), static_cast<RandomItemType>(kind), &item);
                        }
                        script.insert(script.end(), model.script.begin(), model.script.end());
                        if (!special && venue.type == HOUSE_TYPE_MAGIC_SHOP &&
                            (std::to_underlying(item.itemId) == 76 || std::to_underlying(item.itemId) == 77)) {
                            item.Reset();
                            mm8::setItemIdIntoNull(&item, ITEM_POTION_BOTTLE);
                            ++clubReplacements;
                        }
                        item.SetIdentified();
                        record = captureMM8WorldItem(item, mm8::liveInventoryContext());
                        ++delegates;
                    }
                    (bank ? expected[venue.house - 1].special : expected[venue.house - 1].standard)[slot] = shopStockItemBytes(record);
                    ++records;
                }
                ++banks;
            }
            expected[venue.house - 1].deadline = (pParty->GetPlayingTime() +
                Duration::fromDays(houseTable[house].generation_interval_days)).ticks();
            refresh.setEnabled(true);
            shop_generation_trace::ScriptRandom random(script);
            {
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                shop->onHouseEntered(); // Actual public callback invokes the original generators, isolated from cosmetic shelf placement draws.
            }
            EXPECT_EQ(random.index, random.script.size());
            EXPECT_EQ(liveShopStockReceipt(), expected);
            EXPECT_FALSE(pParty->InTheShopFlags[house]);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
            shop_generation_trace::ScriptRandom noDraw({});
            {
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &noDraw);
                shop->onHouseEntered(); // The existing capability is once per real vendor window, not repeated stock publication.
            }
            EXPECT_TRUE(noDraw.bounds.empty());
            EXPECT_EQ(liveShopStockReceipt(), expected);
        });
        refresh.setEnabled(false);
        game.goToGame();
        ++venues;
    }
    EXPECT_EQ(metadataRows, 134);
    EXPECT_GT(clubReplacements, 0);
    EXPECT_EQ(venues, 28);
    EXPECT_EQ(banks, 56);
    EXPECT_EQ(records, 532);
    EXPECT_EQ(delegates, 460);
    EXPECT_EQ(kindDraws, 196);
    EXPECT_EQ(recipes, 36);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_shop_configuration_rows", metadataRows);
    testing::Test::RecordProperty("native_standard_magic_club_replacements", clubReplacements);
    testing::Test::RecordProperty("native_shop_venues", venues);
    testing::Test::RecordProperty("native_shop_bank_traces", banks);
    testing::Test::RecordProperty("native_shop_stock_records", records);
    testing::Test::RecordProperty("native_shop_factory_delegations", delegates);
    testing::Test::RecordProperty("native_shop_kind_draws", kindDraws);
    testing::Test::RecordProperty("native_shop_recipe_draws", recipes);
}
