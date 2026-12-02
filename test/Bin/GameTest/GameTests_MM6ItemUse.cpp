#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ShopStockIdentity.h"
#include "Engine/MM6/MM6SpellItems.h"
#include "Engine/MM6/MM6ShopTitleState.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MM6ItemUse.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/Houses/MM6Shop.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Math/TrigLut.h"

#include "OffscreenCaptureForTest.h"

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
static constexpr ItemId kBlessScroll = static_cast<ItemId>(245);
static constexpr ItemId kCureWoundsScroll = static_cast<ItemId>(270);
static constexpr ItemId kFlyScroll = static_cast<ItemId>(220);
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
    EXPECT_EQ(selectedTape, tape(SPELL_NONE, kFirstAid));
}

GAME_TEST(MM6ItemUse, AllSpellbooksAreLearnedInOneSession) {
    auto knownCount = charTapes.custom(SORCERER, [](const Character &character) {
        int count = 0;
        for (SpellId spell : allRegularSpells())
            count += character.bHaveSpell[spell];
        return count;
    });
    auto booksLeft = tapes.custom([] {
        int count = 0;
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry entry : character.inventory.entries())
                count += mm6::isSpellbookId(entry->itemId);
        return count;
    });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto screen = tapes.screen();
    startNewGameThroughInput(game);
    for (Character &character : pParty->pCharacters) {
        character.inventory.clear();
        for (SpellId spell : allRegularSpells())
            character.bHaveSpell[spell] = false;
    }
    Character &learner = pParty->pCharacters[SORCERER];
    for (SpellId spell : allRegularSpells()) {
        learner.pActiveSkills[skillForSpell(spell)] = CombinedSkillValue(1, MASTERY_NOVICE);
        const int id = std::to_underlying(spell);
        const int owner = (id - 1) % 4;
        const ItemId book = static_cast<ItemId>(mm6::kFirstSpellbookItem + id - 1);
        ASSERT_TRUE(pParty->pCharacters[owner].inventory.tryAdd(Item(book))) << id;
    }
    for (int id = 1; id <= 99; ++id)
        ASSERT_EQ(backpackCount((id - 1) % 4, static_cast<ItemId>(mm6::kFirstSpellbookItem + id - 1)), 1);
    test.startTaping();
    game.tick();
    ASSERT_EQ(knownCount.back(), 0);
    ASSERT_EQ(booksLeft.back(), 99);
    int learned = 0;
    for (int owner = 0; owner < 4; ++owner) {
        openBackpack(game, owner);
        for (int id = owner + 1; id <= 99; id += 4) {
            SCOPED_TRACE(fmt::format("spell={} owner={}", id, owner));
            const SpellId spell = static_cast<SpellId>(id);
            const ItemId book = static_cast<ItemId>(mm6::kFirstSpellbookItem + id - 1);
            ASSERT_FALSE(learner.bHaveSpell[spell]);
            pickUpFromBackpack(game, owner, book);
            ASSERT_EQ(pParty->pPickedItem.itemId, book);
            if (owner == SORCERER)
                game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
            else
                game.pressGuiButton("Game_Character3", BUTTON_RIGHT);
            game.tick();
            ++learned;
            ASSERT_TRUE(learner.bHaveSpell[spell]);
            ASSERT_EQ(knownCount.back(), learned);
            ASSERT_EQ(booksLeft.back(), 99 - learned);
            ASSERT_EQ(held.back(), ITEM_NULL);
            ASSERT_EQ(backpackCount(owner, book), 0);
            ASSERT_EQ(screen.back(), SCREEN_CHARACTERS);
        }
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    EXPECT_EQ(learned, 99);
    for (SpellId spell : allRegularSpells()) {
        EXPECT_TRUE(learner.bHaveSpell[spell]) << std::to_underlying(spell);
        for (int member : {0, 1, 3})
            EXPECT_FALSE(pParty->pCharacters[member].bHaveSpell[spell]) << std::to_underlying(spell);
    }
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
    EXPECT_EQ(selectedTape, tape(SPELL_NONE, kFlameArrow));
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

static std::vector<int> buffPowers(CharacterBuff buff) {
    // The buff's power on each character, 0 for a character without it.
    std::vector<int> result;
    for (const Character &character : pParty->pCharacters)
        result.push_back(character.pCharacterBuffs[buff].Active() ? character.pCharacterBuffs[buff].power : 0);
    return result;
}

static Duration buffTimeLeft(int characterIndex, CharacterBuff buff) {
    const SpellBuff &spellBuff = pParty->pCharacters[characterIndex].pCharacterBuffs[buff];
    return spellBuff.Active() ? spellBuff.expireTime - pParty->GetPlayingTime() : Duration();
}

static void talkToStreetNpc(EngineController &game, int actorId) {
    // Stand next to the street NPC, facing east towards her, and click on her.
    game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos - Vec3f(150, 0, 0), 0);
    game.pointMouseAtActor(actorId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void clickNpcOption(EngineController &game, std::string_view label) {
    // Left click in the middle of the conversation topic with this label.
    ASSERT_NE(pDialogueWindow, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if (button->id.starts_with("NpcDialogue_Option") && button->label == label)
            center = button->rect.center();
    ASSERT_TRUE(center) << "No conversation topic " << label;
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

static void hireDal(EngineController &game) {
    game.runGameRoutine([] { pParty->SetGold(10000, true); });
    talkToStreetNpc(game, 4); // Dal the Acolyte.
    clickNpcOption(game, "Join");
    clickNpcOption(game, "Hire");
}

static void useHirelingAbility(EngineController &game) {
    // Click the first hireling's portrait, then the topic that uses the profession's ability.
    game.pressGuiButton("Game_Hireling1");
    game.tick();
    ASSERT_NE(pDialogueWindow, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_USE_HIRED_NPC_ABILITY))
            center = button->rect.center();
    ASSERT_TRUE(center) << "The hireling offers no ability";
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

GAME_TEST(MM6ItemUse, BlessScrollBlessesTheParty) {
    // Using a spell scroll ended the game.
    auto powerTape = tapes.custom([] { return buffPowers(CHARACTER_BUFF_BLESS); });
    auto timeLeftTape = tapes.custom([] { return buffTimeLeft(KNIGHT, CHARACTER_BUFF_BLESS); });
    auto mpTape = charTapes.mps();
    auto scrollTape = tapes.custom([] { return backpackCount(KNIGHT, kBlessScroll); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto screenTape = tapes.screen();
    auto recoveryTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.timeToRecovery.ticks(); });
    startNewGameThroughInput(game);
    pParty->pCharacters[KNIGHT].inventory.add(Item(kBlessScroll));
    test.startTaping();

    openBackpack(game, KNIGHT);
    pickUpFromBackpack(game, KNIGHT, kBlessScroll);
    game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
    game.tick(2); // The character screen closes, the Knight casts on the next frame.

    EXPECT_EQ(powerTape, tape(std::vector<int>{0, 0, 0, 0}, std::vector<int>{10, 10, 10, 10})); // A scroll casts at Master with skill 5.
    EXPECT_GT(timeLeftTape.max(), Duration::fromMinutes(138)); // 64 minutes and 15 per skill point at Master, less the frame the cast took.
    EXPECT_LE(timeLeftTape.max(), Duration::fromMinutes(139));
    EXPECT_EQ(mpTape, tape({0, 19, 19, 13}));
    EXPECT_EQ(scrollTape, tape(1, 0));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kBlessScroll, ITEM_NULL));
    EXPECT_EQ(screenTape, tape(SCREEN_CHARACTERS, SCREEN_GAME));
    EXPECT_EQ(recoveryTape.max(), 207);
}

GAME_TEST(MM6ItemUse, HeldItemSwapsWithTheClickedItemAtTheGridEdge) {
    startNewGameThroughInput(game);
    Character &character = pParty->pCharacters[KNIGHT];
    character.inventory.clear();
    ItemId large = ITEM_NULL;
    ItemId small = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (id == ITEM_NULL)
            continue;
        const Sizei size = pItemTable->itemSizes[id];
        if (large == ITEM_NULL && size.h >= 4 && size.w <= 2)
            large = id;
        if (small == ITEM_NULL && size == Sizei(1, 1))
            small = id;
    }
    ASSERT_NE(large, ITEM_NULL);
    ASSERT_NE(small, ITEM_NULL);
    character.inventory.add({0, 0}, Item(large));
    character.inventory.add({13, 8}, Item(small));
    openBackpack(game, KNIGHT);
    test.startTaping();
    // Grab the large item near its bottom. Its icon now extends outside the grid when aimed at the last cell.
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + Pointi(0, 3) * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, large);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + Pointi(13, 8) * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, small);
    EXPECT_TRUE(character.inventory.find(large));
    EXPECT_FALSE(character.inventory.find(small));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + Pointi(6, 4) * 32 + Pointi(16, 16));
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(character.inventory.find(small));
    EXPECT_EQ(character.inventory.size(), 2);
}

static void flyScrollUsesRemappedFlightKeysWithoutMana(EngineController &game, TestController &test,
    CommonTapeRecorder &tapes, CharacterTapeRecorder &charTapes, bool capture) {
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto scrollTape = tapes.custom([] { return backpackCount(KNIGHT, kFlyScroll); });
    auto mpTape = charTapes.mp(KNIGHT);
    auto flyingTape = tapes.custom([] { return pParty->bFlying; });
    startNewGameThroughInput(game);
    Character &reader = pParty->pCharacters[KNIGHT];
    ASSERT_EQ(reader.mana, 0);
    ASSERT_FALSE(reader.pActiveSkills[SKILL_AIR]);
    reader.inventory.add(Item(kFlyScroll));
    reader.inventory.add(Item(kFlyScroll));

    // Set the two keys through the same controls the player uses, rather than injecting an action mapping.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    for (const auto &[action, key] : {std::pair(INPUT_ACTION_FLY_UP, PlatformKey::KEY_F15), std::pair(INPUT_ACTION_FLY_DOWN, PlatformKey::KEY_F16)}) {
        game.pressGuiButton(fmt::format("KeyBinding_Row{}", std::to_underlying(action) - 14));
        game.tick();
        game.pressAndReleaseKey(key);
        game.tick(2);
    }
    game.pressGuiButton("KeyBinding_Resume");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(keyboardActionMapping->keyFor(INPUT_ACTION_FLY_UP), PlatformKey::KEY_F15);
    ASSERT_EQ(keyboardActionMapping->keyFor(INPUT_ACTION_FLY_DOWN), PlatformKey::KEY_F16);
    test.startTaping();

    openBackpack(game, KNIGHT);
    pickUpFromBackpack(game, KNIGHT, kFlyScroll);
    game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->FlyActive());
    const float groundZ = pParty->pos.z;
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    EXPECT_FALSE(pParty->bFlying); // The old key no longer rises after remapping.
    game.pressKey(PlatformKey::KEY_F15);
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_F15);
    const float raisedZ = pParty->pos.z;
    EXPECT_GT(raisedZ, groundZ + 100);
    EXPECT_TRUE(pParty->bFlying);
    game.tick(120); // Cross a five-minute drain boundary with no spell points to spend.
    EXPECT_TRUE(pParty->bFlying);
    EXPECT_TRUE(pParty->FlyActive());
    if (capture) {
        const char *path = std::getenv("MM6_FLY_SCROLL_CAPTURE_PATH");
        ASSERT_NE(path, nullptr);
        ASSERT_TRUE(isOffscreenCapturePath(path));
        ASSERT_FALSE(window->isVisible());
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));
    }
    game.pressKey(PlatformKey::KEY_F16);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_F16);
    EXPECT_LT(pParty->pos.z, raisedZ - 20);
    EXPECT_EQ(mpTape, tape(0));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kFlyScroll, ITEM_NULL));
    EXPECT_EQ(scrollTape.back(), 1); // Exactly one of the two scrolls was consumed.
    EXPECT_CONTAINS(flyingTape, true);
}

GAME_TEST(MM6ItemUse, FlyScrollUsesRemappedFlightKeysWithoutMana) {
    flyScrollUsesRemappedFlightKeysWithoutMana(game, test, tapes, charTapes, false);
}

GAME_TEST(MM6ItemUse, DISABLED_FlyScrollFlightCapture) {
    flyScrollUsesRemappedFlightKeysWithoutMana(game, test, tapes, charTapes, true);
}

GAME_TEST(MM6ItemUse, CureWoundsScrollAsksForItsTarget) {
    // A scroll whose spell needs a target asks for it and is used up, also when the choice is cancelled. Without
    // fix_infinite_scrolls it goes back into the backpack, as in vanilla.
    struct Case {
        bool fix;
        bool cancel;
        int scrollsLeft;
    };
    for (const auto &[fix, cancel, scrollsLeft] : {Case{true, false, 0}, Case{true, true, 0}, Case{false, false, 1}}) {
        SCOPED_TRACE(fmt::format("fix={} cancel={}", fix, cancel));
        test.prepareForNextTest();
        engine->config->gameplay.FixInfiniteScrolls.setValue(fix);
        auto hpTape = charTapes.hp(CLERIC);
        auto scrollTape = tapes.custom([] { return backpackCount(KNIGHT, kCureWoundsScroll); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto recoveringTape = charTapes.isRecovering(KNIGHT);
        startNewGameThroughInput(game);
        pParty->pCharacters[CLERIC].health = 5;
        pParty->pCharacters[KNIGHT].inventory.add(Item(kCureWoundsScroll));
        test.startTaping();

        openBackpack(game, KNIGHT);
        pickUpFromBackpack(game, KNIGHT, kCureWoundsScroll);
        game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
        game.tick(2); // The character screen closes, the target picker opens on the next frame.
        game.pressAndReleaseKey(cancel ? PlatformKey::KEY_ESCAPE : characterKey(CLERIC));
        game.tick();

        if (cancel) {
            EXPECT_EQ(hpTape, tape(5));
            EXPECT_EQ(recoveringTape, tape(false));
        } else {
            EXPECT_EQ(hpTape.size(), 2);
            EXPECT_GT(hpTape.delta(), 0);
            EXPECT_EQ(recoveringTape, tape(false, true));
        }
        EXPECT_EQ(scrollTape.back(), scrollsLeft);
        EXPECT_EQ(heldTape.back(), ITEM_NULL);
    }
}

GAME_TEST(MM6ItemUse, RecoveringCharacterCantReadScroll) {
    // A recovering character could read a scroll. Without fix_infinite_scrolls he still can, and a scroll used on a
    // portrait casts on that character without asking, as in vanilla.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixInfiniteScrolls.setValue(fix);
        auto powerTape = tapes.custom([] { return buffPowers(CHARACTER_BUFF_BLESS); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto statusTape = tapes.statusBar();
        startNewGameThroughInput(game);
        pParty->pCharacters[CLERIC].inventory.add(Item(kBlessScroll));
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_A); // The Knight swings at the air and recovers.
        game.tick();
        openBackpack(game, CLERIC);
        pickUpFromBackpack(game, CLERIC, kBlessScroll);
        ASSERT_GT(pParty->pCharacters[KNIGHT].timeToRecovery, 0_ticks);
        game.pressGuiButton("Game_Character1", BUTTON_RIGHT);
        game.tick(2); // Without the fix the character screen closes and the Knight casts on the next frame.

        if (fix) {
            EXPECT_EQ(powerTape, tape(std::vector<int>{0, 0, 0, 0}));
            EXPECT_EQ(heldTape, tape(ITEM_NULL, kBlessScroll));
            EXPECT_CONTAINS(statusTape, "That player is not active");
        } else {
            EXPECT_EQ(powerTape, tape(std::vector<int>{0, 0, 0, 0}, std::vector<int>{10, 10, 10, 10}));
            EXPECT_EQ(heldTape, tape(ITEM_NULL, kBlessScroll, ITEM_NULL));
        }
    }
}

GAME_TEST(MM6ItemUse, HirelingBuffsTheParty) {
    // Using a hired Acolyte's Bless or a Piper's Heroism ended the game.
    for (NpcProfession profession : {NPC_PROFESSION_CHAPLAIN, NPC_PROFESSION_PIPER}) {
        SCOPED_TRACE(fmt::format("profession={}", std::to_underlying(profession)));
        test.prepareForNextTest();
        const CharacterBuff buff = profession == NPC_PROFESSION_CHAPLAIN ? CHARACTER_BUFF_BLESS : CHARACTER_BUFF_HEROISM;
        const CharacterBuff otherBuff = profession == NPC_PROFESSION_CHAPLAIN ? CHARACTER_BUFF_HEROISM : CHARACTER_BUFF_BLESS;
        auto powerTape = tapes.custom([buff] { return buffPowers(buff); });
        auto otherPowerTape = tapes.custom([otherBuff] { return buffPowers(otherBuff); });
        auto timeLeftTape = tapes.custom([buff] { return buffTimeLeft(KNIGHT, buff); });
        auto mpTape = charTapes.mps();
        auto recoveringTape = charTapes.areRecovering();
        auto usedTape = tapes.custom([] { return pParty->pHirelings[0].hasUsedAbility; });
        auto screenTape = tapes.screen();
        startNewGameThroughInput(game);
        hireDal(game);
        pParty->pHirelings[0].profession = profession; // Dal is an Acolyte, MM6's name for the profession that blesses.
        test.startTaping();

        useHirelingAbility(game);

        EXPECT_EQ(powerTape, tape(std::vector<int>{0, 0, 0, 0}, std::vector<int>{5, 5, 5, 5}));
        EXPECT_EQ(otherPowerTape, tape(std::vector<int>{0, 0, 0, 0}));
        EXPECT_EQ(timeLeftTape.max(), Duration::fromHours(2));
        EXPECT_EQ(mpTape, tape({0, 19, 19, 13}));
        EXPECT_EQ(recoveringTape, tape({false, false, false, false}));
        EXPECT_EQ(usedTape, tape(0, 1));
        EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    }
}

GAME_TEST(MM6ItemUse, GateMasterOpensTownPortal) {
    // A hired Gate Master opened MM7's Town Portal book. He opens MM6's town screen, and only a town picked there uses up
    // his ability for the day, without the party's spell points or a turn.
    auto usedTape = tapes.custom([] { return pParty->pHirelings[0].hasUsedAbility; });
    auto mapTape = tapes.map();
    auto windowTape = tapes.custom([] { return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL; });
    auto mpTape = charTapes.mps();
    auto recoveringTape = charTapes.areRecovering();
    startNewGameThroughInput(game);
    hireDal(game);
    pParty->pHirelings[0].profession = NPC_PROFESSION_GATE_MASTER;
    test.startTaping();

    useHirelingAbility(game);
    game.tick(); // The dialogue closes, the town screen opens on the next frame.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    useHirelingAbility(game);
    game.tick();
    game.pressGuiButton("TownPortalBook_Marker3"); // Free Haven.
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(windowTape, tape(WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(usedTape, tape(0, 1));
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm"), pMapTable->GetMapInfo("outc2.odm")));
    EXPECT_EQ(mpTape, tape({0, 19, 19, 13}));
    EXPECT_EQ(recoveringTape, tape({false, false, false, false}));
}

static constexpr ItemId kFireBoltWand = static_cast<ItemId>(140);
static constexpr MonsterId kGoblin = static_cast<MonsterId>(76);

static Item chargedWand(ItemId wand, int charges) {
    Item result(wand);
    result.numCharges = charges;
    result.maxCharges = charges;
    return result;
}

static void equipFromBackpack(EngineController &game, int characterIndex, ItemId item) {
    // The character picks the item up in the backpack, drops it on the paperdoll and closes the character screen.
    openBackpack(game, characterIndex);
    pickUpFromBackpack(game, characterIndex, item);
    game.pressAndReleaseButton(BUTTON_LEFT, kPaperdoll);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static void emptyHands(int characterIndex) {
    CharacterInventory &inventory = pParty->pCharacters[characterIndex].inventory;
    for (ItemSlot slot : {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND, ITEM_SLOT_BOW})
        if (InventoryEntry worn = inventory.entry(slot))
            inventory.take(worn);
}

static int wandCharges(int characterIndex) {
    // Charges of the wand in the character's hand, -1 with no wand there.
    InventoryConstEntry wand = pParty->pCharacters[characterIndex].inventory.entry(ITEM_SLOT_MAIN_HAND);
    return wand && wand->isWand() ? wand->numCharges : -1;
}

static bool hasBrokenWand(int characterIndex) {
    InventoryConstEntry wand = pParty->pCharacters[characterIndex].inventory.entry(ITEM_SLOT_MAIN_HAND);
    return wand && wand->isWand() && wand->IsBroken();
}

static int spawnGoblinAhead(EngineController &game, float distance) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    return game.spawnMonster(pParty->pos + ahead * distance, kGoblin, SPAWN_DUMMY)->id;
}

static void attackAndRecover(EngineController &game, int characterIndex) {
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    while (pParty->pCharacters[characterIndex].timeToRecovery > 0_ticks)
        game.tick(); // The character recovers, a bolt flies and lands.
}

GAME_TEST(MM6ItemUse, WandCastsItsSpellAndRunsDry) {
    // Attacking with a wand in the hand ended the game. A wand casts its spell for a charge. An empty wand stays in
    // the hand and breaks on the next attack, or vanishes with its last charge when destroy_discharged_wands is on.
    for (bool destroy : {false, true}) {
        SCOPED_TRACE(fmt::format("destroy={}", destroy));
        test.prepareForNextTest();
        engine->config->gameplay.DestroyDischargedWands.setValue(destroy);
        startNewGameThroughInput(game);
        emptyHands(KNIGHT);
        pParty->pCharacters[KNIGHT].inventory.add(chargedWand(kFireBoltWand, 1));
        const int goblin = spawnGoblinAhead(game, 800);
        auto chargesTape = tapes.custom([] { return wandCharges(KNIGHT); });
        auto brokenTape = tapes.custom([] { return hasBrokenWand(KNIGHT); });
        auto goblinHpTape = actorTapes.hp(goblin);
        auto mpTape = charTapes.mp(KNIGHT);
        auto spritesTape = tapes.sprites();
        auto recoveryTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.timeToRecovery.ticks(); });
        test.startTaping();

        equipFromBackpack(game, KNIGHT, kFireBoltWand);
        game.pointMouseAtActor(goblin);
        attackAndRecover(game, KNIGHT);
        const int hpAfterBolt = pActors[goblin].hp;
        game.pressAndReleaseKey(characterKey(KNIGHT)); // The Cleric took over while the Knight recovered.
        game.tick();
        attackAndRecover(game, KNIGHT);

        if (destroy) {
            EXPECT_EQ(chargesTape, tape(-1, 1, -1));
            EXPECT_EQ(brokenTape, tape(false));
        } else {
            EXPECT_EQ(chargesTape, tape(-1, 1, 0));
            EXPECT_EQ(brokenTape, tape(false, true));
        }
        EXPECT_LT(hpAfterBolt, goblinHpTape.front());
        EXPECT_EQ(goblinHpTape.back(), hpAfterBolt); // The second attack is a swing at the air.
        EXPECT_EQ(mpTape, tape(0));
        EXPECT_EQ(recoveryTape.filter([](int ticks) { return ticks > 0; }).front(), 228); // Fire Bolt's recovery at Normal, not a weapon's.
    }
}

GAME_TEST(MM6ItemUse, WandHolderPassesHisTurn) {
    // Entering turn-based mode or passing with a wand in the hand ended the game.
    startNewGameThroughInput(game);
    emptyHands(KNIGHT);
    pParty->pCharacters[KNIGHT].inventory.add(chargedWand(kFireBoltWand, 5));
    auto turnBasedTape = tapes.turnBasedMode();
    auto chargesTape = tapes.custom([] { return wandCharges(KNIGHT); });
    auto activeTape = tapes.activeCharacterIndex();
    test.startTaping();

    equipFromBackpack(game, KNIGHT, kFireBoltWand);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_B);
    game.tick();

    EXPECT_EQ(turnBasedTape, tape(false, true));
    EXPECT_EQ(chargesTape, tape(-1, 5));
    EXPECT_EQ(activeTape, tape(0, -1)); // The Knight passed.
}
