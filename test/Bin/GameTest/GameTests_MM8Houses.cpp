#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != classType; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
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
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static constexpr HouseId herbalElixirs = static_cast<HouseId>(42);

static std::string alchemistStockKind(const Item &item) {
    // Names the kind of item in an alchemist's slot. MM8's recipes are items 700 to 731.
    if (item.itemId == ITEM_NULL)
        return "";
    if (item.itemId == ITEM_POTION_BOTTLE)
        return "bottle";
    if (std::to_underlying(item.itemId) >= 700 && std::to_underlying(item.itemId) <= 731)
        return "recipe";
    if (pItemTable->items[item.itemId].type == ITEM_TYPE_REAGENT)
        return "reagent";
    if (pItemTable->items[item.itemId].type == ITEM_TYPE_POTION)
        return "potion";
    return fmt::format("item {}", std::to_underlying(item.itemId));
}

static void enterHouse(EngineController &game, Vec3f doorstep, int yaw) {
    // Teleports in front of a Dagger Wound Island door and presses Space.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), doorstep, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

GAME_TEST(MM8Houses, Boat) {
    // Entering the Dagger Wound Island boat read MM7's route table and crashed.
    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(17000, 21554, 192), 0); // The Windling's dock.
    game.pressGuiButton("HouseDialogue_Option0"); // Four days to Ravenshore.
    game.tick(25); // The captain's line plays before the boat sails.
    game.skipLoadingScreen();
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("out01.odm"), pMapTable->GetMapInfo("out02.odm")));
    EXPECT_EQ(goldTape, tape(200, 125)); // 50 gold times the Windling's 1.5.
    EXPECT_EQ(dayTape, tape(0, 4));
    EXPECT_EQ(pParty->pos, Vec3f(8609, -15609, 265));
    EXPECT_EQ(pParty->_viewYaw, 0);
}

GAME_TEST(MM8Houses, Alchemist) {
    // Herbal Elixirs stocked MM7's recipe numbers, which are other items in MM8, and reagents of MM7's treasure level.
    auto goldTape = tapes.gold();
    auto itemsTape = tapes.custom([] {
        std::vector<int> result;
        for (auto entry : pParty->pCharacters[0].inventory.entries())
            result.push_back(std::to_underlying(entry->itemId));
        return result;
    });
    auto stockTape = tapes.custom([] {
        std::vector<std::string> result;
        for (const Item &item : pParty->standartItemsInShops[herbalElixirs])
            result.push_back(alchemistStockKind(item));
        for (const Item &item : pParty->specialItemsInShops[herbalElixirs])
            result.push_back(alchemistStockKind(item));
        return result;
    });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(5688, 9168, 736), 180); // Herbal Elixirs.
    game.pressGuiButton("HouseDialogue_Option0"); // Buy Standard.
    game.tick();
    const std::array<Item, 12> &shelf = pParty->standartItemsInShops[herbalElixirs];
    const auto reagent = std::ranges::find_if(shelf.begin() + 6, shelf.end(), [](const Item &item) { return item.GetValue() * 2 <= pParty->GetGold(); });
    ASSERT_NE(reagent, shelf.end());
    const int slot = reagent - shelf.begin();
    const ItemId bought = reagent->itemId;
    const int price = reagent->GetValue() * 2; // Herbal Elixirs sells at twice an item's value.
    game.pressAndReleaseButton(BUTTON_LEFT, 40 + 75 * (slot - 6), 300); // The bottom shelf, six items 75 pixels apart.
    game.tick();
    std::vector<std::string> stocked;
    stocked.insert(stocked.end(), 6, "bottle");
    stocked.insert(stocked.end(), 6, "reagent");
    stocked.insert(stocked.end(), 6, "recipe");
    stocked.insert(stocked.end(), 6, "potion");
    std::vector<std::string> sold = stocked;
    sold[slot] = "";
    EXPECT_EQ(stockTape, tape(std::vector<std::string>(24), stocked, sold));
    EXPECT_EQ(goldTape, tape(200, 200 - price));
    EXPECT_FALSE(std::ranges::contains(itemsTape.front(), std::to_underlying(bought)));
    EXPECT_TRUE(std::ranges::contains(itemsTape.back(), std::to_underlying(bought)));
}

GAME_TEST(MM8Houses, Training) {
    // MM8 training charged by MM7's class tiers, so a Troll paid three times the price.
    auto goldTape = tapes.gold();
    auto levelTape = charTapes.level(0);
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_TROLL);
    pParty->pCharacters[0].experience = 1000;
    test.startTaping();
    enterHouse(game, Vec3f(12872, 4680, 736), 90); // Rites of Passage.
    game.pressGuiButton("HouseDialogue_Option0"); // Train to level 2.
    game.tick();
    EXPECT_EQ(goldTape, tape(200, 190));
    EXPECT_EQ(levelTape, tape(1, 2));
    EXPECT_EQ(dayTape, tape(0, 8)); // A week of training, from the next dawn.
}

GAME_TEST(MM8Houses, TempleDonation) {
    // A donation at an MM8 temple ran MM7's reputation rules and cast nothing, where MM8-Rel.exe casts Hour of Power.
    auto goldTape = tapes.gold();
    auto reputationTape = tapes.reputation();
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(9316, 9386, 1792), 0); // Mystic Medicine.
    game.pressGuiButton("HouseDialogue_Option1"); // Donate.
    game.tick(2);
    EXPECT_EQ(goldTape, tape(200, 190));
    EXPECT_EQ(reputationTape, tape(0, -1));
    EXPECT_EQ(hasteTape, tape(false, true));
}

GAME_TEST(MM8Houses, TavernRoom) {
    // An MM8 tavern room cost a gold too much with a discount, which MM7's rules take off the fractional price.
    auto goldTape = tapes.gold();
    auto reputationTape = tapes.reputation();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(9316, 9386, 1792), 0); // Mystic Medicine, where a donation earns a reputation of -1.
    game.pressGuiButton("HouseDialogue_Option1"); // Donate.
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    enterHouse(game, Vec3f(2648, 11200, 736), 0); // The Grog and Grub.
    game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Sleeps until morning.
    game.tick();
    EXPECT_EQ(goldTape, tape(200, 190, 188));
    EXPECT_EQ(dayTape, tape(0, 1));
    EXPECT_EQ(reputationTape, tape(0, -1));
}
