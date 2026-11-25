#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ShopStockIdentity.h"
#include "Engine/MM6/MM6ShopTitleState.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/Houses/MM6Shop.h"

static constexpr AwardId kElementalGuildMember = static_cast<AwardId>(64);
static constexpr int kElementalGuild = 137;
static const Vec3f kGuildDoor(-5384, -1276, 700); // New Sorpigal's elemental guild.

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static constexpr int KNIGHT = 0;
static constexpr int CLERIC = 1;
static constexpr int SORCERER = 2;
static constexpr Pointi kPaperdoll = {550, 200};
static constexpr ItemId kFlameArrowBook = static_cast<ItemId>(301);
static constexpr ItemId kFirstAidBook = static_cast<ItemId>(367);
static constexpr SpellId kFlameArrow = static_cast<SpellId>(2);
static constexpr SpellId kFirstAid = static_cast<SpellId>(68);

static PlatformKey characterKey(int characterIndex) {
    return static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + characterIndex);
}

static void openBackpack(EngineController &game, int characterIndex) {
    game.pressAndReleaseKey(characterKey(characterIndex));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
}

static void pickUpFromBackpack(EngineController &game, int characterIndex, ItemId item) {
    // Left click on the first item with this id in the backpack the character screen shows.
    InventoryEntry entry;
    for (InventoryEntry candidate : pParty->pCharacters[characterIndex].inventory.entries())
        if (candidate.zone() == INVENTORY_ZONE_GRID && candidate->itemId == item && !entry)
            entry = candidate;
    ASSERT_TRUE(entry) << "No item " << std::to_underlying(item) << " in the backpack";
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
}

static int backpackCount(int characterIndex, ItemId item) {
    int result = 0;
    for (InventoryConstEntry entry : pParty->pCharacters[characterIndex].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->itemId == item)
            result++;
    return result;
}

static std::vector<int> guildStock(int house) {
    // Item ids in a spell guild's stock.
    std::vector<int> result;
    for (int slot = 0; slot < 12; ++slot)
        result.push_back(mm6::shopTitleState().stock.records[mm6::guildStockRecordIndex(house, slot, GameTitle::MM6)].itemNumberRaw());
    return result;
}

GAME_TEST(MM6ItemUse, ClericLearnsFirstAidFromBackpack) {
    // Reading the First Aid spellbook the Cleric starts with ended the game.
    auto knownTape = charTapes.custom(CLERIC, [](const Character &character) { return character.bHaveSpell[kFirstAid]; });
    auto bookTape = tapes.custom([] { return backpackCount(CLERIC, kFirstAidBook); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto speechTape = tapes.speeches();
    auto screenTape = tapes.screen();
    auto selectedTape = tapes.custom([] { return spellbookSelectedSpell; });
    startNewGameThroughInput(game);
    test.startTaping();

    openBackpack(game, CLERIC);
    pickUpFromBackpack(game, CLERIC, kFirstAidBook);
    game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SpellBook_Spell1"); // First Aid is the second Body spell.
    game.tick();

    EXPECT_EQ(knownTape, tape(false, true));
    EXPECT_EQ(bookTape, tape(1, 0));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kFirstAidBook, ITEM_NULL));
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_LEARN_SPELL);
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_SPELL_BOOK)); // Learning leaves the character screen open.
    EXPECT_EQ(selectedTape.back(), kFirstAid);
}

GAME_TEST(MM6ItemUse, GuildSpellbookIsLearnedOnce) {
    // Reading a spellbook bought at a guild ended the game. A second copy of a known spell is turned down and kept.
    auto knownTape = charTapes.custom(SORCERER, [](const Character &character) { return character.bHaveSpell[kFlameArrow]; });
    auto bookTape = tapes.custom([] { return backpackCount(SORCERER, kFlameArrowBook); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto goldTape = tapes.gold();
    auto speechTape = tapes.speeches();
    auto soundTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    auto selectedTape = tapes.custom([] { return spellbookSelectedSpell; });
    startNewGameThroughInput(game);
    pParty->pCharacters[SORCERER]._achievedAwardsBits.set(kElementalGuildMember);
    pParty->SetGold(1000);
    test.startTaping();

    game.pressAndReleaseKey(characterKey(SORCERER));
    game.tick();
    game.teleportTo(engine->_currentLoadedMapId, kGuildDoor, 1536);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0"); // Buy Spells.
    game.tick();
    GUIWindow_MM6Shop *guild = dynamic_cast<GUIWindow_MM6Shop *>(window_SpeakInHouse.get());
    ASSERT_NE(guild, nullptr);
    ASSERT_EQ(guildStock(kElementalGuild)[1], std::to_underlying(kFlameArrowBook));
    game.pressAndReleaseButton(BUTTON_LEFT, guild->stockItemRect(1).center());
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    openBackpack(game, SORCERER);
    for (int copy = 0; copy < 2; copy++) {
        pickUpFromBackpack(game, SORCERER, kFlameArrowBook);
        game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SpellBook_Spell1"); // Flame Arrow is the second Fire spell.
    game.tick();

    EXPECT_EQ(knownTape, tape(false, true));
    EXPECT_EQ(bookTape, tape(1, 2, 1, 0)); // The Sorcerer starts with one copy.
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kFlameArrowBook, ITEM_NULL, kFlameArrowBook));
    EXPECT_EQ(goldTape.size(), 2);
    EXPECT_EQ(speechTape.flatten().count(SPEECH_LEARN_SPELL), 1);
    EXPECT_EQ(soundTape.flatten().count(SOUND_error), 1);
    EXPECT_CONTAINS(statusTape, "You already know the Flame Arrow spell");
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_SPELL_BOOK));
    EXPECT_EQ(selectedTape.back(), kFlameArrow);
}

GAME_TEST(MM6ItemUse, KnightCantLearnSpellbook) {
    // A spellbook used on a character without the school's skill is turned down and stays in the hand.
    auto knownTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.bHaveSpell[kFlameArrow]; });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto speechTape = tapes.speeches();
    auto statusTape = tapes.statusBar();
    startNewGameThroughInput(game);
    test.startTaping();

    openBackpack(game, SORCERER);
    pickUpFromBackpack(game, SORCERER, kFlameArrowBook);
    game.pressGuiButton("Game_Character1", BUTTON_RIGHT); // The Knight's portrait.
    game.tick();

    EXPECT_EQ(knownTape, tape(false));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kFlameArrowBook));
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_CANT_LEARN_SPELL);
    EXPECT_MISSES(speechTape.flatten(), SPEECH_LEARN_SPELL);
    EXPECT_CONTAINS(statusTape, "You don't have the skill to learn Flame Arrow");
}
