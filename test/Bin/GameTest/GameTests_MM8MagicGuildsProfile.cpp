#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "Utility/Exception.h"

/** Vexation's Hexes' native guild row: its deadline and all twelve physical groups of twelve item records. */
struct GuildStockReceipt {
    int64_t deadline = 0;
    std::array<std::string, 144> items; // Raw native item bytes, group-major, so the Fire shelf is the first twelve.
    bool operator==(const GuildStockReceipt &) const = default;
};

static int vexationsRow() {
    return std::to_underlying(vexationsHexes) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD);
}

static const std::array<Item, 12> &fireShelf() {
    return pParty->mm8SpellBooksInGuilds.at(vexationsRow()).at(std::to_underlying(MAGIC_SCHOOL_FIRE));
}

static int fireBookPrice(ItemId book) {
    const std::map<ItemId, int> prices = { // Three times the value at Vexation's Hexes.
        {ITEM_SPELLBOOK_TORCH_LIGHT, 300}, {ITEM_SPELLBOOK_FIRE_BOLT, 600}, {ITEM_SPELLBOOK_FIRE_RESISTANCE, 900},
        {ITEM_SPELLBOOK_FIRE_AURA, 1200}, {ITEM_SPELLBOOK_HASTE, 1500}, {ITEM_SPELLBOOK_FIREBALL, 2250}, {ITEM_SPELLBOOK_FIRE_SPIKE, 3000}
    };
    if (!prices.contains(book))
        throw Exception("Vexation's Hexes does not sell item {} on its Fire shelf", std::to_underlying(book));
    return prices.at(book);
}

static std::string itemBytes(const MM8ItemRecord &item) {
    const auto bytes = item.bytes();
    return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static GuildStockReceipt liveGuildReceipt() {
    const auto &context = engine->_mm8SessionResources->view().inventory;
    const auto &stock = pParty->mm8SpellBooksInGuilds.at(vexationsRow());
    GuildStockReceipt result;
    result.deadline = pParty->mm8GuildNextRefreshTime[vexationsHexes].ticks();
    for (int group = 0; group < 12; ++group)
        for (int slot = 0; slot < 12; ++slot)
            result.items[12 * group + slot] = itemBytes(captureMM8WorldItem(stock[group][slot], context));
    return result;
}

static GuildStockReceipt savedGuildReceipt(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Guild stock proof requires its valid primary slot, not backup fallback");
    const MM8PartyRecord record(candidate->session->originalPacket().read("party.bin"));
    auto stores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(record, stores.get());
    GuildStockReceipt result;
    result.deadline = stores->guildRefreshTicks[vexationsRow()];
    for (int group = 0; group < 12; ++group)
        for (int slot = 0; slot < 12; ++slot)
            result.items[12 * group + slot] = itemBytes(stores->guild[vexationsRow()][group][slot]);
    return result;
}

static void expectOnlyFireSlotEmptied(const GuildStockReceipt &before, const GuildStockReceipt &after, int slot) {
    // Only the bought Fire slot differs, the deadline and every other record of the row match.
    EXPECT_EQ(after.deadline, before.deadline);
    for (int index = 0; index < 144; ++index) {
        if (index == slot)
            EXPECT_NE(after.items[index], before.items[index]) << index;
        else
            EXPECT_EQ(after.items[index], before.items[index]) << index;
    }
}

static std::vector<ItemId> fireBooksInPack() {
    std::vector<ItemId> result;
    for (auto entry : pParty->pCharacters[0].inventory.entries())
        if (entry->itemId >= ITEM_SPELLBOOK_TORCH_LIGHT && entry->itemId <= ITEM_SPELLBOOK_FIRE_SPIKE)
            result.push_back(entry->itemId);
    std::ranges::sort(result);
    return result;
}

static void createGuildProfileHero(EngineController &game) {
    // Creates a one-member Necromancer party in the disposable profile and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void clickSecondBook(EngineController &game, const Item &book) {
    // Clicks the book in the second slot, 70 pixels right of the first on the top shelf.
    GraphicsImage *icon = assets->getIcon(book.GetIconName());
    game.pressAndReleaseButton(BUTTON_LEFT, 102 + icon->width() / 2, 206 - icon->height() / 2);
    game.tick();
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_WriteProfile) {
    // A guild purchase must leave its emptied slot, untouched stock, refresh deadline and bought book in an ordinary
    // Save menu save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createGuildProfileHero(game);
    ASSERT_TRUE(fireBooksInPack().empty());
    pParty->SetGold(10000); // Funds fixture.
    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    const GuildStockReceipt stocked = liveGuildReceipt();
    const Item book = fireShelf()[0];
    const int price = fireBookPrice(book.itemId);
    auto goldTape = tapes.gold();
    test.startTaping();
    clickFirstBook(game, book);
    game.goToGame();

    EXPECT_EQ(goldTape, tape(10000, 10000 - price));
    EXPECT_EQ(fireBooksInPack(), std::vector<ItemId>{book.itemId});
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    const GuildStockReceipt bought = liveGuildReceipt();
    expectOnlyFireSlotEmptied(stocked, bought, 0);
    EXPECT_GT(Time::fromTicks(bought.deadline), pParty->GetPlayingTime());
    saveClassProfile(game, true);
    EXPECT_EQ(savedGuildReceipt("save000.mm8"), bought);
    EXPECT_EQ(liveGuildReceipt(), bought);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the guild row and the bought book from the ordinary save, re-entry keeps the stock, and a
    // second purchase quicksaves on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const GuildStockReceipt saved = savedGuildReceipt("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(liveGuildReceipt(), saved);
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    for (int slot = 1; slot < 12; ++slot)
        EXPECT_NE(fireShelf()[slot].itemId, ITEM_NULL) << slot;
    EXPECT_GT(pParty->mm8GuildNextRefreshTime[vexationsHexes], pParty->GetPlayingTime());
    const std::vector<ItemId> first = fireBooksInPack();
    ASSERT_EQ(first.size(), 1);
    const int gold = pParty->GetGold();

    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    EXPECT_EQ(liveGuildReceipt(), saved); // The deadline lies ahead, so opening the shelf restocks nothing.
    const Item second = fireShelf()[1];
    const int price = fireBookPrice(second.itemId);
    auto goldTape = tapes.gold();
    test.startTaping();
    clickSecondBook(game, second);
    game.goToGame();

    EXPECT_EQ(goldTape, tape(gold, gold - price));
    std::vector<ItemId> both = {first[0], second.itemId};
    std::ranges::sort(both);
    EXPECT_EQ(fireBooksInPack(), both);
    const GuildStockReceipt continued = liveGuildReceipt();
    expectOnlyFireSlotEmptied(saved, continued, 1);
    quicksave(game);
    EXPECT_EQ(savedGuildReceipt("quicksave0.mm8"), continued);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process reloads both purchases from the quicksave and rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const GuildStockReceipt first = savedGuildReceipt("save000.mm8");
    const GuildStockReceipt retained = savedGuildReceipt("quicksave0.mm8");
    expectOnlyFireSlotEmptied(first, retained, 1);
    loadClassProfile(game, "quicksave0.mm8");
    EXPECT_EQ(liveGuildReceipt(), retained);
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    EXPECT_EQ(fireShelf()[1].itemId, ITEM_NULL);
    for (int slot = 2; slot < 12; ++slot)
        EXPECT_NE(fireShelf()[slot].itemId, ITEM_NULL) << slot;
    EXPECT_GT(pParty->mm8GuildNextRefreshTime[vexationsHexes], pParty->GetPlayingTime());
    EXPECT_EQ(fireBooksInPack().size(), 2);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
