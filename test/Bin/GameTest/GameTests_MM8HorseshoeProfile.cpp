#include <memory>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8HorseshoeTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8StagedSession.h"

namespace {
std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    return std::make_unique<MM8StagedSession>(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
}
} // namespace

GAME_TEST(MM8HorseshoeProfile, DISABLED_WriteProfile) {
    horseshoe_test::Setting choice("1");
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    horseshoe_test::grant(pParty);
    horseshoe_test::grant(pParty);
    saveClassProfile(game, true);
    const auto original = Blob::copy(ufs->read("saves/save000.mm8"));
    const int start = pParty->pCharacters[0].uSkillPoints;
    horseshoe_test::pick(game);
    const auto cursor = captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(horseshoe_test::item));
    horseshoe_test::onBody(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    EXPECT_TRUE(monsterLootPopupOpen());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    game.pressGuiButton("Horseshoe_Cancel");
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start);
    EXPECT_EQ(captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(horseshoe_test::item)), cursor);
    horseshoe_test::closeInventory(game);
    saveClassProfile(game, false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), original.str());
    const auto canceled = saved("save000.mm8");
    EXPECT_EQ(canceled->party().pCharacters[0].uSkillPoints, start);
    EXPECT_EQ(horseshoe_test::count(canceled->party()), 2);
    EXPECT_EQ(captureMM8ItemFields(canceled->party().pPickedItem, mm8::liveItemDefinition(horseshoe_test::item)), cursor);
}

GAME_TEST(MM8HorseshoeProfile, DISABLED_ContinueProfile) {
    horseshoe_test::Setting choice("1");
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto baseline = saved("save000.mm8.bak");
    const auto canceled = saved("save000.mm8");
    const int start = baseline->party().pCharacters[0].uSkillPoints;
    ASSERT_EQ(canceled->party().pCharacters[0].uSkillPoints, start);
    ASSERT_EQ(horseshoe_test::count(canceled->party()), 2);
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(pParty->pPickedItem.itemId, horseshoe_test::item);
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start);
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    horseshoe_test::onBody(game);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("Horseshoe_Points10");
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start + 10);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(horseshoe_test::count(*pParty), 1);
    horseshoe_test::closeInventory(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto accepted = saved("quicksave0.mm8");
    EXPECT_EQ(accepted->party().pCharacters[0].uSkillPoints, start + 10);
    EXPECT_EQ(horseshoe_test::count(accepted->party()), 1);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8HorseshoeProfile, DISABLED_VerifyRetainedProfile) {
    horseshoe_test::Setting choice("0");
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto baseline = saved("save000.mm8.bak");
    const int start = baseline->party().pCharacters[0].uSkillPoints;
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start);
    EXPECT_EQ(pParty->pPickedItem.itemId, horseshoe_test::item);
    EXPECT_EQ(horseshoe_test::count(*pParty), 2);
    EXPECT_FALSE(monsterLootPopupOpen());
    loadClassProfile(game, "quicksave0.mm8");
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start + 10);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(horseshoe_test::count(*pParty), 1);
    chooseMM8HorseshoeSkillPoints(10);
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, start + 10);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
}
