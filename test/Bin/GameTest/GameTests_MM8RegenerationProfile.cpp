#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8PassiveEffectsTestHelpers.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8StagedSession.h"

namespace {
void verifyGear(const Party &party) {
    ASSERT_EQ(party.pCharacters.size(), 1u);
    const auto &hero = party.pCharacters[0];
    EXPECT_EQ(hero.classType, CLASS_MM8_VAMPIRE);
    EXPECT_EQ(hero.getSkillValue(SKILL_REGENERATION), CombinedSkillValue(1, MASTERY_NOVICE));
    for (int id : {520, 513}) {
        const auto gear = hero.inventory.find(static_cast<ItemId>(id));
        ASSERT_TRUE(gear);
        EXPECT_EQ(gear.zone(), INVENTORY_ZONE_EQUIPMENT);
        EXPECT_FALSE(gear->IsBroken());
        EXPECT_EQ(gear->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
        EXPECT_EQ(gear->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
    }
}

void load(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoActors.value()); // The ordinary loader must retain complete original actor provenance.
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    const MM8StagedSession before(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    const auto items = ore_test::ownedItems(before.party());
    const Time last = before.party().last_regenerated;
    const int health = before.party().pCharacters[0].health;
    const int mana = before.party().pCharacters[0].mana;
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(verifyGear(*pParty));
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->last_regenerated, last); // A partial interval is not reset or caught up twice during load.
    EXPECT_EQ(pParty->pCharacters[0].health, health);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    engine->config->gameplay.RegenStacking.setValue(true);
}
} // namespace

GAME_TEST(MM8RegenerationProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(passive_test::prepareProfile(game));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    saveClassProfile(game, true);
    const MM8StagedSession saved(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    ASSERT_NO_FATAL_FAILURE(verifyGear(saved.party()));
    EXPECT_EQ(saved.party().pCharacters[0].health, 20);
    EXPECT_EQ(saved.party().pCharacters[0].mana, 1);
    EXPECT_EQ(saved.party().last_regenerated, pParty->last_regenerated);
    EXPECT_GT(saved.party().playing_time, saved.party().last_regenerated + Duration::fromMinutes(1));
    EXPECT_LT(saved.party().playing_time, saved.party().last_regenerated + Duration::fromMinutes(4));
}

GAME_TEST(MM8RegenerationProfile, DISABLED_ContinueProfile) {
    ASSERT_NO_FATAL_FAILURE(load(game));
    const std::string primary(ufs->read("saves/save000.mm8").str());
    EXPECT_EQ(pParty->pCharacters[0].health, 20);
    EXPECT_EQ(pParty->pCharacters[0].mana, 1);
    ASSERT_NO_FATAL_FAILURE(passive_test::nextPeriodicTick(game));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    saveClassProfile(game, false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), primary);
    const MM8StagedSession saved(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    EXPECT_EQ(saved.party().pCharacters[0].health, 22);
    EXPECT_EQ(saved.party().pCharacters[0].mana, 2);
    EXPECT_EQ(saved.party().last_regenerated, pParty->last_regenerated);
}

GAME_TEST(MM8RegenerationProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_NO_FATAL_FAILURE(load(game));
    EXPECT_EQ(pParty->pCharacters[0].health, 22);
    EXPECT_EQ(pParty->pCharacters[0].mana, 2);
    const std::string primary(ufs->read("saves/save000.mm8").str());
    const std::string backup(ufs->read("saves/save000.mm8.bak").str());
    ASSERT_NO_FATAL_FAILURE(passive_test::nextPeriodicTick(game));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup);
}
