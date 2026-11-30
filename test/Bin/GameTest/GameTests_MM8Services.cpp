#include <map>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"


#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"

static constexpr HouseId curesAndCurses = static_cast<HouseId>(139);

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

static void enterHouse(EngineController &game, Vec3f doorstep, int yaw) {
    // Teleports in front of a Dagger Wound Island door and presses Space.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), doorstep, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

static std::vector<DialogueId> dialogueOptions() {
    // The options the proprietor offers.
    std::vector<DialogueId> result;
    if (pDialogueWindow)
        for (GUIButton *button : pDialogueWindow->vButtons)
            if (button->id.starts_with("HouseDialogue_Option"))
                result.push_back(static_cast<DialogueId>(button->msg_param));
    return result;
}

GAME_TEST(MM8Guilds, BuyBook) {
    // Entering an MM8 guild threw, where MM8-Rel.exe sells spellbooks from a shelf per school to anyone.
    auto goldTape = tapes.gold();
    auto optionsTape = tapes.custom(dialogueOptions);
    auto itemsTape = tapes.custom([] {
        std::vector<int> result;
        for (auto entry : pParty->pCharacters[0].inventory.entries())
            result.push_back(std::to_underlying(entry->itemId));
        return result;
    });
    auto shelfTape = tapes.custom([] {
        std::vector<int> result;
        for (const Item &item : pParty->mm8SpellBooksInGuilds[std::to_underlying(curesAndCurses) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)][std::to_underlying(MAGIC_SCHOOL_FIRE)])
            result.push_back(std::to_underlying(item.itemId));
        return result;
    });
    createHero(game, CLASS_MM8_NECROMANCER);
    pParty->SetGold(1000);
    test.startTaping();
    enterHouse(game, Vec3f(4400, 11280, 992), 180); // Cures and Curses.
    game.pressGuiButton("HouseDialogue_Option0"); // Fire Magic.
    game.tick();
    const Item &book = pParty->mm8SpellBooksInGuilds[std::to_underlying(curesAndCurses) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)][std::to_underlying(MAGIC_SCHOOL_FIRE)][0];
    const ItemId bought = book.itemId;
    GraphicsImage *icon = assets->getIcon(book.GetIconName());
    game.pressAndReleaseButton(BUTTON_LEFT, 32 + icon->width() / 2, 206 - icon->height() / 2); // The first book stands on the top shelf.
    game.tick();
    const std::map<ItemId, int> prices = { // Twice the value at Cures and Curses.
        {ITEM_SPELLBOOK_TORCH_LIGHT, 200}, {ITEM_SPELLBOOK_FIRE_BOLT, 400}, {ITEM_SPELLBOOK_FIRE_RESISTANCE, 600}, {ITEM_SPELLBOOK_FIRE_AURA, 800}
    };
    EXPECT_EQ(optionsTape, tape(std::vector<DialogueId>(), std::vector<DialogueId>{DIALOGUE_GUILD_BUY_FIRE_BOOKS, DIALOGUE_GUILD_BUY_AIR_BOOKS,
                                DIALOGUE_GUILD_BUY_EARTH_BOOKS, DIALOGUE_GUILD_BUY_WATER_BOOKS, DIALOGUE_LEARN_SKILLS}, std::vector<DialogueId>()));
    ASSERT_EQ(shelfTape.size(), 3);
    EXPECT_EQ(shelfTape.front(), std::vector<int>(12, 0));
    for (int id : shelfTape[1])
        EXPECT_TRUE(prices.contains(static_cast<ItemId>(id))) << id; // The guild sells the first four Fire spells.
    EXPECT_EQ(shelfTape.back()[0], 0);
    EXPECT_EQ(goldTape, tape(1000, 1000 - prices.at(bought)));
    EXPECT_FALSE(std::ranges::contains(itemsTape.front(), std::to_underlying(bought)));
    EXPECT_TRUE(std::ranges::contains(itemsTape.back(), std::to_underlying(bought)));
}

GAME_TEST(MM8Guilds, LearnSkill) {
    // Entering an MM8 guild threw, where MM8-Rel.exe teaches its schools from a Learn Skills menu at the house's skill price.
    auto goldTape = tapes.gold();
    auto optionsTape = tapes.custom(dialogueOptions);
    auto earthTape = charTapes.skillLevel(0, SKILL_EARTH);
    createHero(game, CLASS_MM8_NECROMANCER);
    pParty->SetGold(1000);
    test.startTaping();
    enterHouse(game, Vec3f(4400, 11280, 992), 180); // Cures and Curses.
    game.pressGuiButton("HouseDialogue_Option4"); // Learn Skills.
    game.tick();
    game.pressGuiButton("HouseDialogue_Option2"); // Earth Magic.
    game.tick();
    EXPECT_CONTAINS(optionsTape, (std::vector<DialogueId>{DIALOGUE_LEARN_FIRE, DIALOGUE_LEARN_AIR, DIALOGUE_LEARN_EARTH, DIALOGUE_LEARN_WATER, DIALOGUE_LEARN_LEARNING}));
    EXPECT_EQ(goldTape, tape(1000, 500)); // Its skill column holds 1, against a price column of 2.
    EXPECT_EQ(earthTape, tape(0, 1));
}

GAME_TEST(MM8Skills, TempleTeachesRegeneration) {
    // MM8 temples taught MM7's Unarmed, Dodging and Merchant, where MM8-Rel.exe teaches Regeneration and Merchant.
    auto goldTape = tapes.gold();
    auto optionsTape = tapes.custom(dialogueOptions);
    auto regenerationTape = charTapes.skillLevel(0, SKILL_REGENERATION);
    createHero(game, CLASS_MM8_VAMPIRE);
    pParty->SetGold(1000);
    test.startTaping();
    enterHouse(game, Vec3f(9316, 9386, 1792), 0); // Mystic Medicine.
    game.pressGuiButton("HouseDialogue_Option2"); // Learn Skills.
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0"); // Regeneration.
    game.tick();
    EXPECT_CONTAINS(optionsTape, (std::vector<DialogueId>{DIALOGUE_LEARN_REGENERATION, DIALOGUE_LEARN_MERCHANT}));
    EXPECT_EQ(goldTape, tape(1000, 500));
    EXPECT_EQ(regenerationTape, tape(0, 1));
}

GAME_TEST(MM8Skills, WeaponShopTeachesItsStock) {
    // MM8 weapon shops taught skills by MM7's stock rows, where MM8-Rel.exe teaches the skills of the shop's own item kinds.
    auto goldTape = tapes.gold();
    auto optionsTape = tapes.custom(dialogueOptions);
    auto bowTape = charTapes.skillLevel(0, SKILL_BOW);
    createHero(game, CLASS_MM8_NECROMANCER);
    pParty->SetGold(1000);
    test.startTaping();
    enterHouse(game, Vec3f(6700, 7864, 736), 0); // True Mettle.
    game.pressGuiButton("HouseDialogue_Option3"); // Learn Skills.
    game.tick();
    game.pressGuiButton("HouseDialogue_Option1"); // Bow, the one a Necromancer can learn.
    game.tick();
    EXPECT_CONTAINS(optionsTape, (std::vector<DialogueId>{DIALOGUE_LEARN_SWORD, DIALOGUE_LEARN_BOW, DIALOGUE_LEARN_AXE, DIALOGUE_LEARN_MACE, DIALOGUE_LEARN_STAFF}));
    EXPECT_EQ(goldTape, tape(1000, 500));
    EXPECT_EQ(bowTape, tape(0, 1));
}

