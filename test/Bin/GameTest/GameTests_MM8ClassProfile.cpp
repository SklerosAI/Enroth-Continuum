#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Timer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

// Exact disabled disposable-profile controls. Synthetic providers are selected only in these test bodies at
// Main Menu, before creation or load. This deliberately does not enable the production classes.json loader.
static constexpr std::string_view profileAlpha = "test.class:alpha";
static constexpr std::string_view profileBeta = "test.class:beta";
static constexpr std::string_view profileForm = "test.class:dragoon";
static constexpr std::string_view profilePromotedForm = "test.class:elder-dragoon";
static constexpr uint32_t profileFormVersion = 9;

enum class ProfileClassProvider { WRITER, READER, MISSING_PROVIDER, MISSING_FORM, WRONG_VERSION, WRONG_SHADOW };

static void createClassProfileHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void finishClassProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
        game.tick();
    }
    throw Exception("Registered-class MM8 profile did not reach settled loaded input");
}

static void loadClassProfile(EngineController &game, std::string_view name) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishClassProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

static void saveClassProfile(EngineController &game, bool firstSave) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!firstSave)
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    if (firstSave) {
        game.tick(3);
        for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_U, PlatformKey::KEY_S, PlatformKey::KEY_T}) {
            game.pressAndReleaseKey(key);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

static mm8::ClassFormNativeContext copyProfileNativeClasses(const mm8::ClassFormCatalog &catalog) {
    mm8::ClassFormNativeContext result;
    result.combat = catalog.combatRules();
    result.effectiveRankCaps = catalog.resolve(0).rules.effectiveRankCaps;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        const auto &rules = catalog.resolve(cls).rules;
        result.classes.hpBase[cls] = rules.hpBase;
        result.classes.hpPerLevel[cls] = rules.hpPerLevel;
        result.classes.spBase[cls] = rules.spBase;
        result.classes.spPerLevel[cls] = rules.spPerLevel;
        result.classes.manaAttribute[cls] = rules.manaAttribute;
        result.classes.startingStats[cls] = rules.startingStats;
        result.classes.masteryCaps[cls] = rules.masteryCaps;
        if (cls % 2 == 0)
            result.classes.startingSkills[cls / 2] = rules.startingSkills;
        result.names[cls] = rules.name;
        result.descriptions[cls] = rules.description;
    }
    return result;
}

static std::unique_ptr<MM8SessionResourceBundle> classProfileProvider(ProfileClassProvider mode) {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms || !native.customRecruits || !mm8::startupSessionProfile() ||
        mm8::testing::hasLoadGameOverride() || !ufs->exists(mm8::customRecruitManifestPath))
        throw Exception("Class profile fixture needs its exact admitted native profile and copied startup resources");
    const auto copied = copyProfileNativeClasses(*native.classForms);
    mm8::ClassFormDefinition base;
    base.identity = {mode == ProfileClassProvider::WRONG_SHADOW ? 6 : 4,
        mm8::ClassFormRef{std::string(profileForm), profileFormVersion + (mode == ProfileClassProvider::WRONG_VERSION)}};
    base.rules = native.classForms->resolve(4).rules;
    base.rules.name = "Synthetic profile Dragoon";
    base.rules.hpBase = 123;
    base.rules.hpPerLevel = 7;
    base.rules.spBase = 31;
    base.rules.spPerLevel = 4;
    base.rules.manaAttribute = mm8::ManaAttribute::Intellect;
    base.rules.masteryCaps[*mm8::nativeSkill(SKILL_FIRE)] = 4;
    base.rules.masteryCaps[*mm8::nativeSkill(SKILL_SWORD)] = 0;
    base.rules.masteryCaps[*mm8::nativeSkill(SKILL_ALCHEMY)] = 0;
    base.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)] = 2;
    auto promoted = base;
    promoted.identity.nativeShadow = mode == ProfileClassProvider::WRONG_SHADOW ? 7 : 5;
    promoted.identity.form->id = std::string(profilePromotedForm);
    promoted.rules.name = "Synthetic profile Elder Dragoon";
    promoted.rules.hpBase = 137;
    promoted.rules.hpPerLevel = 8;
    promoted.rules.spBase = 41;
    promoted.rules.spPerLevel = 5;
    promoted.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)] = 0;
    base.promotions.push_back({promoted.identity});
    std::vector<mm8::ClassFormDefinition> forms;
    if (mode != ProfileClassProvider::MISSING_FORM) {
        forms = {base, promoted};
        if (mode == ProfileClassProvider::READER) {
            auto unused = base;
            unused.identity = {0, mm8::ClassFormRef{"test.class:aardvark-form", 3}};
            unused.rules.name = "Unadmitted fixture class";
            unused.promotions.clear();
            forms = {unused, promoted, base}; // Order and unrelated insertion must not redefine saved form identity.
        }
    }
    const mm8::ClassFormCatalog classes(GameTitle::MM8, copied, forms);
    auto definitions = native.customRecruits->definitions();
    if (mode == ProfileClassProvider::READER)
        for (auto &definition : definitions) {
            definition.classType = CLASS_MM8_KNIGHT;
            definition.classForm = mm8::ClassFormRef{std::string(profileForm), profileFormVersion};
        }
    mm8::CustomRecruitRules recruitRules;
    recruitRules.classForms = classes;
    const MM8ExtendedCharacterContext context{native.portraits, native.inventory, native.presentation, native.beacons};
    const mm8::CustomRecruitCatalog recruits(definitions, native.customRecruits->instances(), context, recruitRules);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = &recruits;
    inputs.classForms = mode == ProfileClassProvider::MISSING_PROVIDER ? nullptr : &classes;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

static void assertClassProfileProvider(bool changed) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_NE(resources.classForms, nullptr);
    ASSERT_NE(resources.customRecruits, nullptr);
    const auto alpha = resources.customRecruits->findDefinition("test.class:knight");
    ASSERT_TRUE(alpha);
    EXPECT_EQ(alpha->identity.definitionVersion, 1u);
    EXPECT_EQ(alpha->level, changed ? 20 : 3);
    EXPECT_EQ(alpha->name, changed ? "Changed class Alpha" : "Profile class Alpha");
    EXPECT_EQ(resources.customRecruits->instances().size(), changed ? 3u : 2u);
    EXPECT_EQ(resources.classForms->registeredForms().size(), changed ? 3u : 2u);
    if (changed) {
        EXPECT_EQ(resources.customRecruits->instances().front().instanceId, "test.class:aardvark");
        EXPECT_TRUE(alpha->classForm);
    } else {
        EXPECT_FALSE(alpha->classForm);
    }
}

static void normalizeClassProfileCharacter(Character *character) {
    character->inventory.clear();
    character->conditions.resetAll();
    character->pCharacterBuffs.fill(SpellBuff{});
    character->mm8CharacterBuffs.fill(SpellBuff{});
    character->_stats.fill(13); // Selected native bonus table is neutral at13, not10.
    character->_statBonuses.fill(0);
    character->uLevel = 10;
    character->sLevelModifier = 0;
    character->sAgeModifier = 0;
    character->uBirthYear = pParty->uCurrentYear - 20;
    character->setSkillValue(SKILL_BODYBUILDING, CombinedSkillValue(3, MASTERY_EXPERT));
    character->setSkillValue(SKILL_MEDITATION, CombinedSkillValue(2, MASTERY_EXPERT));
    character->setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
    character->setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    character->experience = 45000;
    character->uSkillPoints = 37;
}

static void assertClassProfileState(const Party &party, bool promoted) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(profileAlpha), 50u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(profileBeta), 51u);
    EXPECT_FALSE(party.pCharacters.mm8RosterForInstance("test.class:aardvark"));
    ASSERT_EQ(party.pCharacters.size(), 2u);
    EXPECT_EQ(party.pCharacters.rosterIdAt(0), promoted ? 51u : 0u);
    EXPECT_EQ(party.pCharacters.rosterIdAt(1), promoted ? 0u : 51u);
    EXPECT_FALSE(party.pCharacters.activeIndexForRoster(49));
    EXPECT_FALSE(party.pCharacters.activeIndexForRoster(50));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(party.pCharacters.mm8FirstHirePaid(51));
    EXPECT_EQ(party.GetGold(), 4321);
    EXPECT_TRUE(party.architectRingClaimed);
    EXPECT_TRUE(party.pCharacters.rosterAt(50).architectAlchemyTraining);
    for (size_t roster : {size_t{0}, size_t{49}, size_t{50}, size_t{51}}) {
        SCOPED_TRACE(roster);
        const auto &character = party.pCharacters.rosterAt(roster);
        const bool changed = promoted && (roster == 0 || roster == 50);
        EXPECT_EQ(character.classType, changed ? CLASS_MM8_CHAMPION : CLASS_MM8_KNIGHT);
        EXPECT_EQ(character.mm8ClassForm, (mm8::ClassFormRef{
            std::string(changed ? profilePromotedForm : profileForm), profileFormVersion}));
        EXPECT_EQ(character.uLevel, 10);
        EXPECT_EQ(character.health, roster == 0 ? 17 : roster == 49 ? 23 : roster == 50 ? 19 : 21);
        EXPECT_EQ(character.mana, roster == 0 ? 3 : roster == 49 ? 9 : roster == 50 ? 5 : 7);
        EXPECT_EQ(character.experience, 45000u);
        EXPECT_EQ(character.uSkillPoints, 37u);
        EXPECT_EQ(character.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_EQ(character.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
        EXPECT_EQ(character.name, roster == 0 ? "Retained native" : roster == 49 ? "Retained dormant native" :
            roster == 50 ? "Retained class Alpha" : "Retained class Beta");
    }
    ASSERT_TRUE(party.pCharacters.rosterAt(0).inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(party.pCharacters.rosterAt(0).inventory.entry(ITEM_SLOT_RING1)->itemId, static_cast<ItemId>(798));
}

static void assertClassProfileLiveRules(bool promoted) {
    for (size_t roster : {size_t{0}, size_t{49}, size_t{50}, size_t{51}}) {
        SCOPED_TRACE(roster);
        auto &character = pParty->pCharacters.rosterAt(roster);
        const bool changed = promoted && (roster == 0 || roster == 50);
        // The Architect's Ring adds five effective Bodybuilding/Meditation ranks on roster0 only.
        EXPECT_EQ(character.GetMaxHealth(), roster == 0 ? (changed ? 345 : 305) : (changed ? 265 : 235));
        EXPECT_EQ(character.GetMaxMana(), roster == 0 ? (changed ? 161 : 127) : (changed ? 111 : 87));
        EXPECT_EQ(character.maxSkillMastery(SKILL_FIRE), MASTERY_GRANDMASTER);
        EXPECT_EQ(character.maxSkillMastery(SKILL_SWORD), MASTERY_NONE);
        EXPECT_EQ(character.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NONE);
        EXPECT_EQ(character.getActualSkillValue(SKILL_FIRE), changed ? CombinedSkillValue::none() : CombinedSkillValue(2, MASTERY_GRANDMASTER));
    }
    auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(hero.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    EXPECT_EQ(hero.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    const Item ring = hero.inventory.take(hero.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(hero.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(hero.GetMaxHealth(), promoted ? 265 : 235);
    EXPECT_EQ(hero.GetMaxMana(), promoted ? 111 : 87);
    ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_RING1, ring));
    EXPECT_EQ(hero.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NONE);
}

static void assertClassProfilePacket(std::string_view slot, bool promoted) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup);
    assertClassProfileState(candidate->session->party(), promoted);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(candidate->session->originalPacket()).requiresClassForms);
    MM8ClassFormState forms;
    decodeMM8ClassFormState(candidate->session->originalPacket().read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &forms);
    EXPECT_EQ(forms.characters.size(), 52u);
}

static void restoreClassProfileProvider(EngineController &game, std::unique_ptr<MM8SessionResourceBundle> previous) {
    game.goToMainMenu();
    game.runGameRoutine([&] {
        // Discard only this process's fixture refs before restoring the ordinary startup provider.
        for (auto &character : pParty->pCharacters.roster())
            character.mm8ClassForm.reset();
        engine->_mm8SessionResources = std::move(previous);
    });
}

GAME_TEST(MM8ClassProfile, DISABLED_WriteProfile) {
    game.goToMainMenu();
    auto replacement = classProfileProvider(ProfileClassProvider::WRITER);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { restoreClassProfileProvider(game, std::move(previous)); });
    assertClassProfileProvider(false);
    createClassProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    saveClassProfile(game, true);
    {
        const auto native = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
            engine->_mm8SessionResources->view());
        ASSERT_TRUE(native);
        EXPECT_FALSE(readMM8SessionOwnerFeatures(native->session->originalPacket()).requiresClassForms);
    }
    game.runGameRoutine([&] {
        pParty->pCharacters.rosterAt(49) = pParty->pCharacters.rosterAt(0);
        pParty->pPartyBuffs.fill(SpellBuff{});
        for (size_t roster : {size_t{0}, size_t{49}, size_t{50}, size_t{51}}) {
            auto &character = pParty->pCharacters.rosterAt(roster);
            normalizeClassProfileCharacter(&character);
            character.classType = CLASS_MM8_KNIGHT;
            // Explicit initial-identity fixture. Later promotion uses the actual checked transaction below.
            character.mm8ClassForm = mm8::ClassFormRef{std::string(profileForm), profileFormVersion};
            character.health = roster == 0 ? 17 : roster == 49 ? 23 : roster == 50 ? 19 : 21;
            character.mana = roster == 0 ? 3 : roster == 49 ? 9 : roster == 50 ? 5 : 7;
            character.name = roster == 0 ? "Retained native" : roster == 49 ? "Retained dormant native" :
                roster == 50 ? "Retained class Alpha" : "Retained class Beta";
        }
        Item ringFields(static_cast<ItemId>(798)); // Temporary Alchemy, no learned-state grant.
        ringFields.SetIdentified();
        Item ring;
        createMM8GeneratedItem(ringFields, {ringFields.itemId, pItemTable->items[ringFields.itemId].type}, &ring);
        ASSERT_TRUE(pParty->pCharacters.rosterAt(0).inventory.equip(ITEM_SLOT_RING1, ring));
        pParty->architectRingClaimed = true;
        pParty->pCharacters.rosterAt(50).architectAlchemyTraining = true;
        pParty->pCharacters.setMM8FirstHirePaid(50, true);
        pParty->pCharacters.setMM8FirstHirePaid(51, false);
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 51});
        pParty->setActiveCharacterIndex(0);
        pParty->SetGold(4321);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        assertClassProfileLiveRules(false);
    });
    assertClassProfileState(*pParty, false);
    saveClassProfile(game, false); // Primary needs classes, its independently valid older backup is native-only.
    assertClassProfilePacket("save000.mm8", false);
    const MM8StagedSession backup(ufs->read("saves/save000.mm8.bak"), engine->_mm8SessionResources->view());
    EXPECT_FALSE(readMM8SessionOwnerFeatures(backup.originalPacket()).requiresClassForms);
    EXPECT_EQ(backup.party().pCharacters.rosterSize(), 52u);
}

GAME_TEST(MM8ClassProfile, DISABLED_ReloadProfile) {
    game.goToMainMenu();
    auto replacement = classProfileProvider(ProfileClassProvider::READER);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { restoreClassProfileProvider(game, std::move(previous)); });
    assertClassProfileProvider(true);
    loadClassProfile(game, "save000.mm8");
    assertClassProfileState(*pParty, false);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    game.runGameRoutine([&] {
        assertClassProfileLiveRules(false);
        std::vector<mm8::CharacterClassTransitionRequest> requests;
        for (size_t roster : {size_t{0}, size_t{50}}) {
            const auto &character = pParty->pCharacters.rosterAt(roster);
            requests.push_back({pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
                mm8::characterClassIdentity(character), {5, mm8::ClassFormRef{std::string(profilePromotedForm), profileFormVersion}}});
        }
        auto promotion = mm8::prepareCharacterClassPromotions(requests);
        ASSERT_TRUE(promotion.commit()); // Both active/native and inactive/additional changes share one publication.
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{51, 0});
        pParty->setActiveCharacterIndex(1);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        assertClassProfileLiveRules(true);
    });
    assertClassProfileState(*pParty, true); // Wounded current vitals and historical learned skills survived promotion.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    assertClassProfilePacket("quicksave0.mm8", true);
    assertClassProfilePacket("save000.mm8", false); // The earlier primary/native-only backup remain independent.
}

GAME_TEST(MM8ClassProfile, DISABLED_VerifyRetainedProfile) {
    game.goToMainMenu();
    auto replacement = classProfileProvider(ProfileClassProvider::READER);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { restoreClassProfileProvider(game, std::move(previous)); });
    assertClassProfileProvider(true);
    loadClassProfile(game, "quicksave0.mm8");
    assertClassProfileState(*pParty, true);
    game.runGameRoutine([&] { assertClassProfileLiveRules(true); });
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(*retained).requiresClassForms);
    assertClassProfilePacket("quicksave0.mm8", true);
    assertClassProfilePacket("save000.mm8", false);
}

static void refuseClassProfile(EngineController &game, ProfileClassProvider mode) {
    game.goToMainMenu();
    auto replacement = classProfileProvider(mode);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { restoreClassProfileProvider(game, std::move(previous)); });
    const auto &resources = engine->_mm8SessionResources->view();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    // A complete staged candidate proves the backup is independently usable with precisely this selected provider.
    // Refusal must therefore be compatibility, rather than "both files happened to be corrupt".
    const MM8StagedSession nativeBackup(backup, resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(nativeBackup.originalPacket()).requiresClassForms);
    EXPECT_EQ(nativeBackup.party().pCharacters.rosterSize(), 52u);
    const auto generation = mm8SessionBackingGeneration();
    const auto playingTime = pParty->playing_time;
    const auto clock = gameTimer->time();
    const auto paused = gameTimer->isPaused();
    const auto rosterSize = pParty->pCharacters.rosterSize();
    const auto screen = current_screen_type;
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources),
        mm8::SessionCompatibilityError);
    EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(primary.data()), primary.size()), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(pParty->playing_time, playingTime);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(gameTimer->isPaused(), paused);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), rosterSize);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    EXPECT_EQ(current_screen_type, screen);
}

GAME_TEST(MM8ClassProfile, DISABLED_RefuseMissingProvider) {
    refuseClassProfile(game, ProfileClassProvider::MISSING_PROVIDER);
}

GAME_TEST(MM8ClassProfile, DISABLED_RefuseMissingForm) {
    refuseClassProfile(game, ProfileClassProvider::MISSING_FORM);
}

GAME_TEST(MM8ClassProfile, DISABLED_RefuseVersion) {
    refuseClassProfile(game, ProfileClassProvider::WRONG_VERSION);
}

GAME_TEST(MM8ClassProfile, DISABLED_RefuseShadow) {
    refuseClassProfile(game, ProfileClassProvider::WRONG_SHADOW);
}
