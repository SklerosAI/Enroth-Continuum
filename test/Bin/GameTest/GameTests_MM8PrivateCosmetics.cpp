#include <array>
#include <cstdlib>

#include "Testing/Game/GameTest.h"
#include "MM8PrivateModsTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "Io/KeyboardActionMapping.h"

GAME_TEST(MM8PrivateCosmetics, RetainedPortraitsFollowFivePositionsInactiveOwnersAndFaceGuards) {
    private_mm8_test::Files files;
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    files.install(*pParty);
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::expectRetained(*pParty));
    pack_test::setOrder(std::array<size_t, 5>{4, 3, 2, 1, 0}, 0);
    for (int position = 0; position < 5; ++position) {
        game.pressAndReleaseKey(platformKeyForDigit(position + 1));
        game.tick();
        EXPECT_EQ(pParty->activeCharacterIndex(), position);
        const auto roster = pParty->pCharacters.rosterIdAt(position);
        ASSERT_NE(optionalMM8Portrait(pParty->activeCharacter()), nullptr);
        EXPECT_EQ(optionalMM8Portrait(pParty->activeCharacter())->rgba()[40][29], private_mm8_test::normalColor(roster));
    }
    pack_test::setOrder(std::array<size_t, 4>{4, 3, 2, 1}, 0);
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::expectRetained(*pParty)); // Retained0 is inactive.
    auto &inactive = pParty->pCharacters.rosterAt(0);
    const auto face = inactive.uCurrentFace;
    inactive.uCurrentFace = (face + 1) % 30; // Declared alternate native-face guard fixture, restored before input/save.
    EXPECT_EQ(optionalMM8Portrait(inactive), nullptr);
    inactive.uCurrentFace = face;
    EXPECT_EQ(optionalMM8Portrait(inactive)->rgba()[40][29], private_mm8_test::normalColor(0));
}

GAME_TEST(MM8PrivateCosmetics, MoodAssetsAndDisabledNativeFallbackDoNotChangeTheBody) {
    private_mm8_test::Files files;
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    files.install(*pParty);
    files.write(*pParty, 0, "hurt", private_mm8_test::hurtColor);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto face = hero.uCurrentFace;
    const auto voice = hero.uVoiceID;
    const auto identity = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    hero.playEmotion(PORTRAIT_DMGRECVD_MAJOR, Duration::fromDays(1)); // Explicit response fixture, not damage acquisition.
    ASSERT_NE(optionalMM8Portrait(hero), nullptr);
    EXPECT_EQ(optionalMM8Portrait(hero)->rgba()[40][29], private_mm8_test::hurtColor);
    files.setEnabled(false);
    EXPECT_EQ(optionalMM8Portrait(hero), nullptr);
    EXPECT_EQ(optionalMM8PortraitReport().status, mm8::mods::PrivateModStatus::DISABLED);
    files.setEnabled(true);
    EXPECT_EQ(optionalMM8Portrait(hero)->rgba()[40][29], private_mm8_test::hurtColor);
    EXPECT_EQ(hero.uCurrentFace, face);
    EXPECT_EQ(hero.uVoiceID, voice);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, identity);
}

GAME_TEST(MM8PrivateCosmetics, StartupArmorValuesReachOrdinaryEquipAndActualArmorClass) {
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    const ItemId armor = static_cast<ItemId>(84); // Independently checked selected native Armor/Leather template, native AC4+0.
    ASSERT_EQ(pItemTable->items[armor].type, ITEM_TYPE_ARMOUR);
    ASSERT_EQ(pItemTable->items[armor].skill, SKILL_LEATHER);
    const auto report = pItemTable->mm8PrivateArmorReport();
    auto expected = mm8::mods::armorOverridesEnabled(GameTitle::MM8) ?
        mm8::mods::PrivateModStatus::LOADED : mm8::mods::PrivateModStatus::DISABLED;
    if (const char *mode = std::getenv("ENROTH_MM8_PRIVATE_ARMOR_EXPECT")) {
        const std::string_view value(mode);
        ASSERT_TRUE(value == "loaded" || value == "ignored" || value == "disabled");
        expected = value == "loaded" ? mm8::mods::PrivateModStatus::LOADED : value == "ignored" ?
            mm8::mods::PrivateModStatus::IGNORED : mm8::mods::PrivateModStatus::DISABLED;
    }
    ASSERT_EQ(report.status, expected); // A broken enabled loader cannot pass by silently taking the native branch.
    const bool loaded = report.status == mm8::mods::PrivateModStatus::LOADED;
    if (loaded) {
        ASSERT_EQ(report.loaded, 1); // Dedicated startup fixture: armor.tsv contains84<TAB>17<TAB>23.
        EXPECT_EQ(pItemTable->items[armor].damageDice, 17);
        EXPECT_EQ(pItemTable->items[armor].damageMod, 23);
    } else {
        EXPECT_EQ(pItemTable->items[armor].damageDice, 4);
        EXPECT_EQ(pItemTable->items[armor].damageMod, 0);
    }
    auto &hero = pParty->pCharacters[0];
    ASSERT_TRUE(hero.getSkillValue(SKILL_LEATHER));
    ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_ARMOUR));
    auto entry = hero.inventory.find(armor);
    if (!entry)
        entry = mm8::addItemById(&hero.inventory, armor, std::to_underlying(ITEM_IDENTIFIED)); // Explicit native equipment source fixture.
    ASSERT_TRUE(entry);
    const int beforeItems = hero.GetItemsBonus(ATTRIBUTE_AC_BONUS);
    const int beforeAC = hero.GetActualAC();
    const auto count = hero.inventory.size();
    const Pointi cell = entry.geometry().topLeft();
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + cell * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, armor);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, armor);
    EXPECT_EQ(hero.inventory.size(), count);
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_AC_BONUS) - beforeItems, loaded ? 40 : 4);
    EXPECT_GE(hero.GetActualAC() - beforeAC, loaded ? 40 : 4);
    game.goToGame();
}

GAME_TEST(MM8PrivateCosmetics, DISABLED_PortraitCapture) {
    const char *capture = std::getenv("ENROTH_MM8_PRIVATE_PORTRAIT_CAPTURE");
    if (!capture)
        GTEST_SKIP() << "Run the separate guarded hidden optional-portrait capture";
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    private_mm8_test::Files files;
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    files.install(*pParty);
    pack_test::setOrder(std::array<size_t, 5>{4, 3, 2, 1, 0}, 0);
    const auto frame = drawOffscreenGameFrame(game);
    for (int position = 0; position < 5; ++position) {
        const Pointi point = mm8HudPortraitPosition(position) + Pointi(29, 40);
        EXPECT_EQ(frame[point.y][point.x], private_mm8_test::normalColor(4 - position));
    }
    writeOffscreenCapture(capture, frame);
}
