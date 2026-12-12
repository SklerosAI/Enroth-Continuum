#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8VendorTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "GUI/UI/Houses/Shops.h"

#include "Utility/Exception.h"

namespace {
constexpr HouseId vendorShop = static_cast<HouseId>(1);
constexpr HouseId vendorGuild = static_cast<HouseId>(139);

struct VendorReceipt {
    int64_t shopDeadline = 0;
    int64_t guildDeadline = 0;
    int64_t gold = 0;
    std::array<std::string, 24> shop;
    std::array<std::string, 144> guild;
    std::vector<std::string> inventory;
    bool operator==(const VendorReceipt &) const = default;
};

std::string recordBytes(const MM8ItemRecord &item) {
    const auto bytes = item.bytes();
    return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

void captureVendorInventory(const Party &party, VendorReceipt *result) {
    result->gold = party.GetGold();
    const auto &context = engine->_mm8SessionResources->view().inventory;
    for (const auto &entry : party.pCharacters[0].inventory.entries())
        result->inventory.push_back(fmt::format("{}:{}", entry.index(), recordBytes(captureMM8WorldItem(*entry, context))));
}

VendorReceipt liveVendorReceipt() {
    VendorReceipt result;
    const auto &context = engine->_mm8SessionResources->view().inventory;
    const int row = std::to_underlying(vendorGuild) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD);
    result.shopDeadline = pParty->PartyTimes.shopNextRefreshTime[vendorShop].ticks();
    result.guildDeadline = pParty->mm8GuildNextRefreshTime[vendorGuild].ticks();
    for (int slot = 0; slot < 12; ++slot) {
        result.shop[slot] = recordBytes(captureMM8WorldItem(pParty->standartItemsInShops[vendorShop][slot], context));
        result.shop[12 + slot] = recordBytes(captureMM8WorldItem(pParty->specialItemsInShops[vendorShop][slot], context));
    }
    for (int group = 0; group < 12; ++group)
        for (int slot = 0; slot < 12; ++slot)
            result.guild[12 * group + slot] = recordBytes(captureMM8WorldItem(pParty->mm8SpellBooksInGuilds.at(row)[group][slot], context));
    captureVendorInventory(*pParty, &result);
    return result;
}

std::unique_ptr<MM8StagedSession> savedVendorSession(std::string_view name) {
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("Vendor continuation requires its primary ordinary save");
    return std::move(candidate->session);
}

VendorReceipt savedVendorReceipt(std::string_view name) {
    const auto session = savedVendorSession(name);
    const MM8PartyRecord party(session->originalPacket().read("party.bin"));
    auto stores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(party, stores.get());
    const int row = std::to_underlying(vendorGuild) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD);
    VendorReceipt result;
    result.shopDeadline = stores->shopRefreshTicks[std::to_underlying(vendorShop)];
    result.guildDeadline = stores->guildRefreshTicks[row];
    for (int slot = 0; slot < 12; ++slot) {
        result.shop[slot] = recordBytes(stores->normal[std::to_underlying(vendorShop)][slot]);
        result.shop[12 + slot] = recordBytes(stores->special[std::to_underlying(vendorShop)][slot]);
    }
    for (int group = 0; group < 12; ++group)
        for (int slot = 0; slot < 12; ++slot)
            result.guild[12 * group + slot] = recordBytes(stores->guild[row][group][slot]);
    captureVendorInventory(session->party(), &result);
    return result;
}

void enterVendorShop(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out01.odm", vendorShop);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

const Item &vendorFireBook() {
    const int row = std::to_underlying(vendorGuild) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD);
    return pParty->mm8SpellBooksInGuilds.at(row).at(std::to_underlying(MAGIC_SCHOOL_FIRE))[0];
}

void expectPurchaseHoles() {
    EXPECT_EQ(pParty->standartItemsInShops[vendorShop][0].itemId, ITEM_NULL);
    EXPECT_EQ(vendorFireBook().itemId, ITEM_NULL);
    EXPECT_GT(Time::fromTicks(liveVendorReceipt().shopDeadline), pParty->GetPlayingTime());
    EXPECT_GT(Time::fromTicks(liveVendorReceipt().guildDeadline), pParty->GetPlayingTime());
}
} // namespace

GAME_TEST(MM8VendorProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    MM8VendorRefreshFlags flags(true);
    createClassProfileHero(game);
    pParty->SetGold(10000); // Declared funds fixture. Both purchased items come from native generated stock.
    enterVendorShop(game);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_NE(shop_ui_items_in_store[0], nullptr);
    ASSERT_NE(pParty->standartItemsInShops[vendorShop][0].itemId, ITEM_NULL);
    game.pressAndReleaseButton(BUTTON_LEFT, 60, weaponYPos[0] + 30 + shop_ui_items_in_store[0]->height() / 2);
    game.tick();
    ASSERT_EQ(pParty->standartItemsInShops[vendorShop][0].itemId, ITEM_NULL);
    enterGuild(game, "out01.odm", vendorGuild);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    const Item book = vendorFireBook();
    ASSERT_NE(book.itemId, ITEM_NULL);
    clickFirstBook(game, book);
    ASSERT_EQ(vendorFireBook().itemId, ITEM_NULL);
    ASSERT_LT(pParty->GetGold(), 10000);
    game.goToGame();
    const VendorReceipt bought = liveVendorReceipt();
    expectPurchaseHoles();
    saveClassProfile(game, true);
    EXPECT_EQ(savedVendorReceipt("save000.mm8"), bought);
    EXPECT_EQ(liveVendorReceipt(), bought);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8VendorProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    MM8VendorRefreshFlags flags(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const VendorReceipt bought = savedVendorReceipt("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(liveVendorReceipt(), bought); // Loading with the option on is not a new vendor visit.
    expectPurchaseHoles();
    flags.setEnabled(false);
    enterVendorShop(game);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    EXPECT_EQ(liveVendorReceipt(), bought);
    enterGuild(game, "out01.odm", vendorGuild);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    EXPECT_EQ(liveVendorReceipt(), bought); // Turning it off restores the retained native deadlines.
    flags.setEnabled(true);
    enterVendorShop(game);
    EXPECT_NE(pParty->standartItemsInShops[vendorShop][0].itemId, ITEM_NULL);
    enterGuild(game, "out01.odm", vendorGuild);
    EXPECT_NE(vendorFireBook().itemId, ITEM_NULL);
    const VendorReceipt refreshed = liveVendorReceipt();
    EXPECT_EQ(refreshed.gold, bought.gold);
    EXPECT_EQ(refreshed.inventory, bought.inventory);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    EXPECT_EQ(savedVendorReceipt("quicksave0.mm8"), refreshed);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8VendorProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    MM8VendorRefreshFlags flags(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const VendorReceipt retained = savedVendorReceipt("quicksave0.mm8");
    loadClassProfile(game, "quicksave0.mm8");
    EXPECT_EQ(liveVendorReceipt(), retained);
    flags.setEnabled(false);
    enterVendorShop(game);
    enterGuild(game, "out01.odm", vendorGuild);
    EXPECT_EQ(liveVendorReceipt(), retained);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
