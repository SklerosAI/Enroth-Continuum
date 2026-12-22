#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8DragoonProfileTestHelpers.h"
#include "Engine/MM8/MM8Valkyrie.h"

namespace {
void prepareLearnedBase(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(dragoon_test::begin(game));
    ASSERT_NO_FATAL_FAILURE(dragoon_test::finish(game, true)); // Ordinary Plate + Water optional choices.
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(false));
    for (Skill skill : {SKILL_SPEAR, SKILL_AIR, SKILL_WATER})
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue::novice());
    ASSERT_NO_FATAL_FAILURE(dragoon_test::buyAndLearn(game, SKILL_AIR, dragoon_test::airSpellNumber));
    ASSERT_NO_FATAL_FAILURE(dragoon_test::buyAndLearn(game, SKILL_WATER, dragoon_test::waterSpellNumber));
    // Declared state fixtures exercise the floor and preservation predicates; native creation does not offer Intellect2.
    hero._stats[ATTRIBUTE_INTELLIGENCE] = 2;
    hero.mana = 0;
    ASSERT_NO_FATAL_FAILURE(dragoon_test::equipStartingSpearAndPlate(game)); // Real creation grants and paperdoll input.
    const auto spear = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(spear);
    spear->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA6); // Explicit opaque-byte persistence canary only.
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::firstHire(game));
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::dismissRehire(game));
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::expectState(*pParty, false));
}
} // namespace

GAME_TEST(MM8DragoonProfile, DISABLED_WriteNativeBaseline) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto baseline = dragoon_profile::saved("save000.mm8");
    EXPECT_FALSE(readMM8SessionOwnerFeatures(baseline->originalPacket()).requiresClassForms);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(baseline->originalPacket()).requiresExtendedRoster);
}

GAME_TEST(MM8DragoonProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::expectProvider());
    const auto nativeBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 51u); // The baseline was written without the option and gains Valkyrie.
    EXPECT_EQ(pParty->pCharacters.mm8RosterForInstance(mm8::valkyrieInstanceId), std::optional<size_t>(50));
    EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    // Start an actual new registered-class character, retaining the preexisting native save as the overwrite backup.
    engine->config->debug.NoDamage.setValue(true); // Explicit purchase/Inn door-placement isolation.
    ASSERT_NO_FATAL_FAILURE(prepareLearnedBase(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto base = dragoon_profile::saved("save000.mm8");
    EXPECT_TRUE(readMM8SessionOwnerFeatures(base->originalPacket()).requiresClassForms);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(base->originalPacket()).requiresExtendedRoster);
    dragoon_profile::expectState(base->party(), false);
    dragoon_profile::expectRetained(base->party(), *pParty);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), nativeBytes.str());
}

GAME_TEST(MM8DragoonProfile, DISABLED_ContinueProfile) {
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::expectProvider());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backupBytes = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto base = dragoon_profile::saved("save000.mm8");
    engine->config->debug.NoDamage.setValue(true); // Native door placement is isolated from unrelated combat.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    dragoon_profile::expectState(*pParty, false);
    dragoon_profile::expectRetained(*pParty, base->party());
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::dismissRehire(game));
    const auto recruitBinding = pParty->pCharacters.mm8BindingForRoster(dragoon_profile::recruitRoster(*pParty));
    ASSERT_NO_FATAL_FAILURE(dragoon_test::promoteNativeKnight(game)); // Original NPC/topic/quest transaction, not SetClass.
    dragoon_profile::expectState(*pParty, true); // Both occupied base Dragoons are native-family promotion participants.
    dragoon_profile::expectBinding(pParty->pCharacters.mm8BindingForRoster(dragoon_profile::recruitRoster(*pParty)), recruitBinding);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto promoted = dragoon_profile::saved("quicksave0.mm8");
    dragoon_profile::expectState(promoted->party(), true);
    dragoon_profile::expectRetained(promoted->party(), *pParty);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backupBytes.str());
}

GAME_TEST(MM8DragoonProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::expectProvider());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backupBytes = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto base = dragoon_profile::saved("save000.mm8");
    const auto promoted = dragoon_profile::saved("quicksave0.mm8");
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    dragoon_profile::expectState(*pParty, false);
    dragoon_profile::expectRetained(*pParty, base->party());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    dragoon_profile::expectState(*pParty, true);
    dragoon_profile::expectRetained(*pParty, promoted->party());
    auto missing = engine->_mm8SessionResources->view();
    const mm8::ClassFormCatalog nativeOnly(GameTitle::MM8, copyProfileNativeClasses(*missing.classForms), {});
    missing.classForms = &nativeOnly; // Explicit absence of the registered definitions, retaining native capability.
    const MM8StagedSession nativeBackup(backupBytes, missing);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(nativeBackup.originalPacket()).requiresClassForms);
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::refuseFiles(missing));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backupBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8DragoonProfile, DISABLED_AdoptDisabledProfile) {
    // A save with a Dragoon and Valkyrie loads while the Dragoon option is off, and the option turns on.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    engine->config->debug.NoDamage.setValue(true);
    auto option = tapes.custom([] { return mm8::mods::dragoonClassEnabled(GameTitle::MM8); });
    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2); // Pause-menu messages are handled after their first draw.
    test.stopTaping();
    EXPECT_EQ(option, tape(false, true));
    EXPECT_CONTAINS(texts.back(), std::string("Dragoon class: On"));
    EXPECT_CONTAINS(texts.back(), std::string("Custom recruits: 1 loaded"));
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::expectProvider());
    dragoon_profile::expectState(*pParty, false);
    EXPECT_EQ(pParty->pCharacters.mm8RosterForInstance(mm8::valkyrieInstanceId), std::optional<size_t>(50));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
}

GAME_TEST(MM8DragoonProfile, DISABLED_RefuseDisabledProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    for (std::string_view slot : {"save000.mm8", "quicksave0.mm8"}) {
        EXPECT_FALSE(profileSlotRefusal(slot).empty()) << slot; // Their recruit manifest is missing too.
        EXPECT_EQ(loadMenuRefusal(slot), profileSlotRefusal(slot)) << slot;
    }
    EXPECT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    game.goToMainMenu();
    const auto &resources = engine->_mm8SessionResources->view();
    const auto nativeBytes = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const MM8StagedSession nativeBackup(nativeBytes, resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(nativeBackup.originalPacket()).requiresClassForms);
    EXPECT_EQ(nativeBackup.party().pCharacters.rosterSize(), 50u);
    // A real native world supplies the unchanged live-owner witness. Main Menu has no published MM8 characters.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(dragoon_profile::refuseFiles(resources));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), nativeBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
