#include <memory>
#include <optional>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8EnhancedMinotaurTestHelpers.h"

#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"

namespace {
std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    return std::make_unique<MM8StagedSession>(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
}

void expectRetainedHero(const Party &actual, const Party &expected) {
    ASSERT_EQ(actual.pCharacters.size(), 1u);
    const Character &a = actual.pCharacters[0];
    const Character &b = expected.pCharacters[0];
    EXPECT_EQ(mm8::characterClassIdentity(a), mm8::characterClassIdentity(b));
    EXPECT_EQ(a.name, b.name);
    EXPECT_EQ(a.uCurrentFace, b.uCurrentFace);
    EXPECT_EQ(a.uVoiceID, b.uVoiceID);
    EXPECT_EQ(a.uSkillPoints, b.uSkillPoints);
    EXPECT_EQ(a.uLevel, b.uLevel);
    EXPECT_EQ(a.experience, b.experience);
    for (Attribute stat : allStatAttributes())
        EXPECT_EQ(a._stats[stat], b._stats[stat]);
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        EXPECT_EQ(a.getSkillValue(*mm8::engineSkill(skill)), b.getSkillValue(*mm8::engineSkill(skill)));
}
} // namespace

GAME_TEST(MM8EnhancedMinotaurProfile, DISABLED_WriteNativeBaseline) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    enhanced_minotaur_test::begin(game, std::nullopt);
    enhanced_minotaur_test::finish(game);
    EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    saveClassProfile(game, true);
    const auto native = saved("save000.mm8");
    EXPECT_FALSE(readMM8SessionOwnerFeatures(native->originalPacket()).requiresClassForms);
}

GAME_TEST(MM8EnhancedMinotaurProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    ASSERT_TRUE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
    const auto native = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto expected = saved("save000.mm8"); // Detached native-source adoption already validates every retained body.
    loadClassProfile(game, "save000.mm8"); // Actual existing/native save continuation, not a class setter fixture.
    const auto path = *engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(path, false));
    expectRetainedHero(*pParty, expected->party());
    for (const auto &character : pParty->pCharacters.roster()) {
        const auto nativeClass = mm8::nativeClass(character.classType);
        if (nativeClass && (*nativeClass == 8 || *nativeClass == 9))
            EXPECT_EQ(mm8::characterClassIdentity(character), mm8::enhancedMinotaurClass(path, *nativeClass == 9));
    }
    saveClassProfile(game, false);
    const auto primary = saved("save000.mm8");
    EXPECT_TRUE(readMM8SessionOwnerFeatures(primary->originalPacket()).requiresClassForms);
    expectRetainedHero(primary->party(), *pParty);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), native.str());
}

GAME_TEST(MM8EnhancedMinotaurProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto expected = saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    expectRetainedHero(*pParty, expected->party());
    EXPECT_GT(pParty->pCharacters[0].GetMaxMana(), 0);
    ItemId helmet = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (std::to_underlying(id) >= 1 && std::to_underlying(id) <= 802 && pItemTable->items[id].type == ITEM_TYPE_HELMET) {
            helmet = id;
            break;
        }
    ASSERT_NE(helmet, ITEM_NULL);
    Character &hero = pParty->pCharacters[0];
    const CharacterInventory inventory = hero.inventory;
    Item forbidden;
    mm8::setItemIdIntoNull(&forbidden, helmet, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_HELMET));
    hero.inventory.equip(ITEM_SLOT_HELMET, forbidden); // Bypass only creates an explicit invalid retained-gear fixture.
    EXPECT_FALSE(mm8::saveSession("quicksave0.mm8", "Incompatible equipped fixture", mm8::SessionSaveBoundary::QuickInput));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    hero.inventory = inventory;
    game.pressAndReleaseKey(PlatformKey::KEY_UP);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = saved("quicksave0.mm8");
    expectRetainedHero(quick->party(), expected->party());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8EnhancedMinotaurProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto expected = saved("save000.mm8");
    loadClassProfile(game, "quicksave0.mm8");
    expectRetainedHero(*pParty, expected->party());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
}

GAME_TEST(MM8EnhancedMinotaurProfile, DISABLED_RefuseDisabledProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto &resources = engine->_mm8SessionResources->view();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const MM8StagedSession nativeBackup(backup, resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(nativeBackup.originalPacket()).requiresClassForms);
    const auto generation = mm8SessionBackingGeneration();
    const auto time = pParty->GetPlayingTime();
    const auto clock = gameTimer->time();
    const auto paused = gameTimer->isPaused();
    const auto screen = current_screen_type;
    const size_t rosterSize = pParty->pCharacters.rosterSize();
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources), mm8::SessionCompatibilityError);
    EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(primary.data()), primary.size()), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(gameTimer->isPaused(), paused);
    EXPECT_EQ(current_screen_type, screen);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), rosterSize);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}
