#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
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

#include "GUI/UI/UIStatusBar.h"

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

static std::unique_ptr<MM8StagedSession> savedSession(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Guild stock proof requires its valid primary slot, not backup fallback");
    return std::move(candidate->session);
}

static GuildStockReceipt savedGuildReceipt(std::string_view name) {
    const MM8PartyRecord record(savedSession(name)->originalPacket().read("party.bin"));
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

static std::string itemSignature(const Item &item) {
    return fmt::format("{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}", std::to_underlying(item.itemId), std::to_underlying(item.flags),
        item.potionPower, item.goldAmount, item.standardEnchantment ? std::to_underlying(*item.standardEnchantment) : -1,
        item.standardEnchantmentStrength, std::to_underlying(item.specialEnchantment), item.numCharges, item.maxCharges,
        item.lichJarCharacterIndex, item.enchantmentExpirationTime.ticks());
}

static std::string boughtSignature(const Item &shelved) {
    // The pack copy of a shelf book, which the guild identifies as it sells it.
    Item bought = shelved;
    bought.SetIdentified();
    return itemSignature(bought);
}

static std::vector<std::string> packSignatures(const Party &party) {
    // Every item the hero carries, equipped or packed, in a stable order.
    std::vector<std::string> result;
    for (auto entry : party.pCharacters[0].inventory.entries())
        result.push_back(itemSignature(*entry));
    std::ranges::sort(result);
    return result;
}

static std::vector<std::string> withBought(std::vector<std::string> pack, const Item &shelved) {
    pack.push_back(boughtSignature(shelved));
    std::ranges::sort(pack);
    return pack;
}

static const Item &savedFireBook(const MM8StagedSession &session, int slot) {
    return session.party().mm8SpellBooksInGuilds.at(vexationsRow()).at(std::to_underlying(MAGIC_SCHOOL_FIRE)).at(slot);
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
    // A guild purchase must leave its emptied slot, untouched stock, refresh deadline, gold and exact bought book in an
    // ordinary Save menu save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createGuildProfileHero(game);
    pParty->SetGold(10000); // Funds fixture.
    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    const GuildStockReceipt stocked = liveGuildReceipt();
    const Item book = fireShelf()[0];
    ASSERT_NE(book.itemId, ITEM_NULL);
    const int price = fireBookPrice(book.itemId);
    const std::vector<std::string> expectedPack = withBought(packSignatures(*pParty), book);
    auto goldTape = tapes.gold();
    test.startTaping();
    game.tick(); // Record the loaded or initial purse before the purchase input.
    clickFirstBook(game, book);
    game.goToGame();

    EXPECT_EQ(goldTape, tape(10000, 10000 - price));
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    const GuildStockReceipt bought = liveGuildReceipt();
    expectOnlyFireSlotEmptied(stocked, bought, 0);
    EXPECT_GT(Time::fromTicks(bought.deadline), pParty->GetPlayingTime());
    saveClassProfile(game, true);
    const auto saved = savedSession("save000.mm8");
    EXPECT_EQ(saved->party().GetGold(), 10000 - price);
    EXPECT_EQ(packSignatures(saved->party()), expectedPack);
    EXPECT_EQ(savedGuildReceipt("save000.mm8"), bought);
    EXPECT_EQ(liveGuildReceipt(), bought);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the guild row, gold and pack of the ordinary save, re-entry keeps the stock, and a second
    // purchase quicksaves on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto session = savedSession("save000.mm8");
    const GuildStockReceipt saved = savedGuildReceipt("save000.mm8");
    const int64_t savedGold = session->party().GetGold();
    const std::vector<std::string> savedPack = packSignatures(session->party());
    const Item second = savedFireBook(*session, 1);
    ASSERT_NE(second.itemId, ITEM_NULL);
    const int price = fireBookPrice(second.itemId);
    const std::vector<std::string> expectedPack = withBought(savedPack, second);
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(pParty->GetGold(), savedGold);
    EXPECT_EQ(packSignatures(*pParty), savedPack);
    EXPECT_EQ(liveGuildReceipt(), saved);
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    for (int slot = 1; slot < 12; ++slot)
        EXPECT_NE(fireShelf()[slot].itemId, ITEM_NULL) << slot;
    EXPECT_GT(pParty->mm8GuildNextRefreshTime[vexationsHexes], pParty->GetPlayingTime());

    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    EXPECT_EQ(liveGuildReceipt(), saved); // The deadline lies ahead, so opening the shelf restocks nothing.
    EXPECT_EQ(itemSignature(fireShelf()[1]), itemSignature(second));
    auto goldTape = tapes.gold();
    test.startTaping();
    game.tick(); // Record the loaded or initial purse before the purchase input.
    clickSecondBook(game, second);
    game.goToGame();

    EXPECT_EQ(goldTape, tape(savedGold, savedGold - price));
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    const GuildStockReceipt continued = liveGuildReceipt();
    expectOnlyFireSlotEmptied(saved, continued, 1);
    quicksave(game);
    const auto quick = savedSession("quicksave0.mm8");
    EXPECT_EQ(quick->party().GetGold(), savedGold - price);
    EXPECT_EQ(packSignatures(quick->party()), expectedPack);
    EXPECT_EQ(savedGuildReceipt("quicksave0.mm8"), continued);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

struct RetainedGuildExpectation {
    int64_t gold;
    std::vector<std::string> pack;
    GuildStockReceipt stock;
};

static RetainedGuildExpectation expectRetainedGuildFiles() {
    const auto first = savedSession("save000.mm8");
    const auto retained = savedSession("quicksave0.mm8");
    const Item second = savedFireBook(*first, 1);
    const int64_t expectedGold = first->party().GetGold() - fireBookPrice(second.itemId);
    const std::vector<std::string> expectedPack = withBought(packSignatures(first->party()), second);
    EXPECT_EQ(retained->party().GetGold(), expectedGold);
    EXPECT_EQ(packSignatures(retained->party()), expectedPack);
    const GuildStockReceipt retainedStock = savedGuildReceipt("quicksave0.mm8");
    expectOnlyFireSlotEmptied(savedGuildReceipt("save000.mm8"), retainedStock, 1);
    return {expectedGold, expectedPack, retainedStock};
}

static void expectLoadedGuild(const RetainedGuildExpectation &expected) {
    EXPECT_EQ(pParty->GetGold(), expected.gold);
    EXPECT_EQ(packSignatures(*pParty), expected.pack);
    EXPECT_EQ(liveGuildReceipt(), expected.stock);
    EXPECT_EQ(fireShelf()[0].itemId, ITEM_NULL);
    EXPECT_EQ(fireShelf()[1].itemId, ITEM_NULL);
    for (int slot = 2; slot < 12; ++slot)
        EXPECT_NE(fireShelf()[slot].itemId, ITEM_NULL) << slot;
    EXPECT_GT(pParty->mm8GuildNextRefreshTime[vexationsHexes], pParty->GetPlayingTime());
}

static std::vector<std::pair<std::string, std::string>> retainedGuildSaveBytes() {
    std::vector<std::pair<std::string, std::string>> result;
    for (std::string_view name : {"save000.mm8", "save000.mm8.bak", "autosave.mm8", "autosave.mm8.bak",
                                 "quicksave0.mm8", "quicksave0.mm8.bak", "quicksave1.mm8", "quicksave1.mm8.bak"}) {
        const std::string path = fmt::format("saves/{}", name);
        if (ufs->exists(path))
            result.emplace_back(path, std::string(ufs->read(path).str()));
    }
    return result;
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process reloads both purchases from the quicksave and rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto expected = expectRetainedGuildFiles();
    loadClassProfile(game, "quicksave0.mm8");
    expectLoadedGuild(expected);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8MagicGuildsProfile, DISABLED_CaptureRetainedProfile) {
    // The retained ordinary session shows both purchased holes and its native gold without writing a save.
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_TRUE(mm8::startupSessionProfile());
    const char *path = std::getenv("MM8_MAGIC_GUILD_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const auto saves = retainedGuildSaveBytes();
    const auto expected = expectRetainedGuildFiles();
    loadClassProfile(game, "quicksave0.mm8");
    expectLoadedGuild(expected);
    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    expectLoadedGuild(expected);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_TRUE(window_SpeakInHouse);
    EXPECT_EQ(window_SpeakInHouse->houseId(), vexationsHexes);
    EXPECT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    game.moveMouse({620, 460});
    game.tick();
    engine->_statusBar->setEvent("A prior status message must not overlap the guild prompt"); // Explicit render fixture.
    const RgbaImage withPriorStatus = drawOffscreenGameFrame(game, true);
    engine->_statusBar->clearAll();
    const RgbaImage withoutPriorStatus = drawOffscreenGameFrame(game, true);
    int differingStatusPixels = 0;
    for (int y = 367; y < 387; ++y)
        for (int x = 0; x < 482; ++x)
            differingStatusPixels += withPriorStatus[y][x] != withoutPriorStatus[y][x];
    EXPECT_EQ(differingStatusPixels, 0); // A forced shelf prompt replaces, rather than paints over, the earlier status.
    writeOffscreenCapture(path, withoutPriorStatus);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    expectLoadedGuild(expected);
    EXPECT_EQ(retainedGuildSaveBytes(), saves);
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
