#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Mods/HorseshoeSkillPoints.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIMonsterLoot.h"

#include "Library/FileSystem/Interface/FileSystem.h"

#include "MM6SideQuests.h"
#include "OffscreenCaptureForTest.h"

namespace {

class ScopedHorseshoeFlag {
 public:
    explicit ScopedHorseshoeFlag(const char *value) {
        _key = engine->gameTitle() == GameTitle::MM6 ? "ENROTH_MM6_HORSESHOE_SKILL_POINTS" :
                                                      "ENROTH_MM7_HORSESHOE_SKILL_POINTS";
        if (const char *original = std::getenv(_key))
            _original = original;
        if (value)
            ::setenv(_key, value, 1);
        else
            ::unsetenv(_key);
    }

    ~ScopedHorseshoeFlag() {
        if (_original)
            ::setenv(_key, _original->c_str(), 1);
        else
            ::unsetenv(_key);
    }

 private:
    const char *_key = nullptr;
    std::optional<std::string> _original;
};

ItemId nativeHorseshoe() {
    return engine->gameTitle() == GameTitle::MM6 ? static_cast<ItemId>(463) : ITEM_HORSESHOE;
}

int horseshoesInBackpack() {
    int count = 0;
    for (const Character &character : pParty->pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            if (entry.zone() == INVENTORY_ZONE_GRID && entry->itemId == nativeHorseshoe())
                ++count;
    return count;
}

void startHorseshoeGame(EngineController &game, int count) {
    if (engine->gameTitle() == GameTitle::MM6)
        startMM6SideQuestGame(game);
    else
        game.startNewGame();
    for (Character &character : pParty->pCharacters) {
        character.inventory.clear();
        character.uSkillPoints = 0;
    }
    for (int index = 0; index < count; ++index)
        ASSERT_TRUE(pParty->pCharacters[1].inventory.tryAdd(Item(nativeHorseshoe())));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
}

void pickUpHorseshoe(EngineController &game) {
    InventoryEntry horseshoe;
    for (InventoryEntry entry : pParty->pCharacters[1].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->itemId == nativeHorseshoe() && !horseshoe)
            horseshoe = entry;
    ASSERT_TRUE(horseshoe);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + horseshoe.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, nativeHorseshoe());
}

void useOnBody(EngineController &game) {
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
    game.tick();
}

void useOnThirdPortrait(EngineController &game) {
    game.pressGuiButton("Game_Character3", BUTTON_RIGHT);
    game.tick();
}

void nativeTwoPoints(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                     CharacterTapeRecorder &charTapes) {
    // MM6 horseshoes were rejected because item use recognized only MM7's item number.
    ScopedHorseshoeFlag flag("0");
    startHorseshoeGame(game, 2);
    auto points = charTapes.custom([](const Character &character) { return character.uSkillPoints; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto remaining = tapes.custom(horseshoesInBackpack);
    test.startTaping();
    game.tick();

    pickUpHorseshoe(game);
    useOnBody(game);
    EXPECT_FALSE(monsterLootPopupOpen());
    pickUpHorseshoe(game);
    useOnThirdPortrait(game);
    EXPECT_FALSE(monsterLootPopupOpen());

    EXPECT_EQ(points.delta(), tape(0, 2, 2, 0));
    EXPECT_EQ(held, tape(ITEM_NULL, nativeHorseshoe(), ITEM_NULL, nativeHorseshoe(), ITEM_NULL));
    EXPECT_EQ(remaining, tape(2, 1, 0));
    EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
}

void allChoiceValues(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                     CharacterTapeRecorder &charTapes) {
    // A default-enabled horseshoe choice waits for one of the nine bounded rewards before consuming the item.
    ScopedHorseshoeFlag flag(nullptr);
    startHorseshoeGame(game, 9);
    auto points = charTapes.custom([](const Character &character) { return character.uSkillPoints; });
    auto remaining = tapes.custom(horseshoesInBackpack);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    int awardedBody = 0;
    int awardedPortrait = 0;
    for (int choice = 2; choice <= 10; ++choice) {
        SCOPED_TRACE(choice);
        pickUpHorseshoe(game);
        if (choice % 2 == 0)
            useOnBody(game);
        else
            useOnThirdPortrait(game);
        ASSERT_TRUE(monsterLootPopupOpen());
        ASSERT_EQ(points.back(), tape(0, awardedBody, awardedPortrait, 0));
        ASSERT_EQ(held.back(), nativeHorseshoe());
        ASSERT_TRUE(gameTimer->isPaused());
        if (choice == 2) {
            game.pressAndReleaseKey(PlatformKey::KEY_F5);
            game.tick();
            EXPECT_TRUE(monsterLootPopupOpen());
            const char *extension = engine->gameTitle() == GameTitle::MM6 ? "ec6" : "mm7";
            for (int slot = 0; slot < 5; ++slot)
                EXPECT_FALSE(ufs->exists(fmt::format("saves/quicksave{}.{}", slot, extension)));
        }
        game.pressGuiButton(fmt::format("Horseshoe_Points{}", choice));
        game.tick();
        if (choice % 2 == 0)
            awardedBody += choice;
        else
            awardedPortrait += choice;
        ASSERT_FALSE(monsterLootPopupOpen());
        ASSERT_EQ(held.back(), ITEM_NULL);
        ASSERT_EQ(points.back(), tape(0, awardedBody, awardedPortrait, 0));
        ASSERT_EQ(remaining.back(), 10 - choice);
        ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    }
    EXPECT_EQ(points.delta(), tape(0, 30, 24, 0));
    EXPECT_EQ(gold.size(), 1u);
}

void cancelAndChangeRecipient(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                              CharacterTapeRecorder &charTapes) {
    // Cancel keeps the same horseshoe, and reopening on a different recipient must not award the previous target.
    ScopedHorseshoeFlag flag("1");
    startHorseshoeGame(game, 1);
    auto points = charTapes.custom([](const Character &character) { return character.uSkillPoints; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    pickUpHorseshoe(game);
    useOnThirdPortrait(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("Horseshoe_Cancel");
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    ASSERT_EQ(held.back(), nativeHorseshoe());
    EXPECT_EQ(points.back(), tape(0, 0, 0, 0));
    useOnThirdPortrait(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    ASSERT_EQ(held.back(), nativeHorseshoe());
    useOnBody(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("Horseshoe_Points7");
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(410, 270));
    game.tick();

    EXPECT_EQ(points.delta(), tape(0, 7, 0, 0));
    EXPECT_EQ(held, tape(ITEM_NULL, nativeHorseshoe(), ITEM_NULL));
    EXPECT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_MONSTER_LOOT, SCREEN_CHARACTERS,
                            SCREEN_MONSTER_LOOT, SCREEN_CHARACTERS, SCREEN_MONSTER_LOOT, SCREEN_CHARACTERS));
}

void captureHorseshoeChoice(EngineController &game) {
    // Capture the actual default-enabled horseshoe selection over the character screen.
    ScopedHorseshoeFlag flag(nullptr);
    const char *prefix = std::getenv(engine->gameTitle() == GameTitle::MM6 ?
                                   "MM6_HORSESHOE_CAPTURE_PATH" : "MM7_HORSESHOE_CAPTURE_PATH");
    ASSERT_NE(prefix, nullptr);
    const std::string path = fmt::format("{}-popup.png", prefix);
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    startHorseshoeGame(game, 1);
    pickUpHorseshoe(game);
    useOnBody(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    game.pressGuiButton("Horseshoe_Cancel");
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    ASSERT_EQ(pParty->pPickedItem.itemId, nativeHorseshoe());
}

} // namespace

GAME_TEST(MM6HorseshoeSkillPoints, DisabledModBodyAndPortraitGiveTwoPoints) {
    nativeTwoPoints(game, test, tapes, charTapes);
}

GAME_TEST(MM7HorseshoeSkillPoints, DisabledModBodyAndPortraitGiveTwoPoints) {
    nativeTwoPoints(game, test, tapes, charTapes);
}

GAME_TEST(MM6HorseshoeSkillPoints, DefaultChoiceOffersTwoThroughTenAndBlocksSave) {
    allChoiceValues(game, test, tapes, charTapes);
}

GAME_TEST(MM7HorseshoeSkillPoints, DefaultChoiceOffersTwoThroughTenAndBlocksSave) {
    allChoiceValues(game, test, tapes, charTapes);
}

GAME_TEST(MM6HorseshoeSkillPoints, CancelReopenChangesRecipientAndConsumesOnce) {
    cancelAndChangeRecipient(game, test, tapes, charTapes);
}

GAME_TEST(MM7HorseshoeSkillPoints, CancelReopenChangesRecipientAndConsumesOnce) {
    cancelAndChangeRecipient(game, test, tapes, charTapes);
}

GAME_TEST(MM6OffscreenFrame, DISABLED_HorseshoeSkillPointCapture) {
    captureHorseshoeChoice(game);
}

GAME_TEST(MM7OffscreenFrame, DISABLED_HorseshoeSkillPointCapture) {
    captureHorseshoeChoice(game);
}
