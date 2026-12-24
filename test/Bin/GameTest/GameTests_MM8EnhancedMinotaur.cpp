#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnhancedMinotaurTestHelpers.h"
#include "MM8MinotaurPromotionTestHelpers.h"
#include "MM8MinotaurRecruitTestHelpers.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/SpellFxRenderer.h"
#include "Io/KeyboardActionMapping.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

using minotaur_recruit_test::dismissAtInn;
using minotaur_recruit_test::enterInn;
using minotaur_recruit_test::hireAtInn;
using minotaur_recruit_test::hireNativeRecruit;
using minotaur_recruit_test::leaveHouse;
using minotaur_recruit_test::nativeRecruit;
using minotaur_recruit_test::rosterIds;

static std::unique_ptr<MM8SessionResourceBundle> nativeMinotaurRecruitResources() {
    // The selected resources plus one recruits.json definition with the native Minotaur class and no class form.
    const auto &selected = engine->_mm8SessionResources->view();
    mm8::CustomRecruitRules rules;
    rules.classForms = *selected.classForms;
    rules.enhancedMinotaurDefaultPath = selected.enhancedMinotaurDefaultPath;
    const auto face = std::ranges::find_if(selected.portraits.nativeClasses, [](int native) { return native / 2 == 4; });
    if (face == selected.portraits.nativeClasses.end())
        throw Exception("Minotaur portrait missing from the selected resources");
    const int portrait = static_cast<int>(face - selected.portraits.nativeClasses.begin());
    MemoryFileSystem files("native-minotaur-recruit");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(fmt::format(R"({{"version":1,"game":"mm8","definitions":[
        {{"id":"test.extra:minotaur","version":1,"name":"Extra Minotaur","nativeClass":8,"portrait":{},"voice":{},
          "equipment":"none","level":5}}],
        "instances":[{{"id":"test.extra:bull","definition":"test.extra:minotaur","version":1}}]}})", portrait, portrait)));
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, selected.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.classForms = selected.classForms;
    inputs.enhancedMinotaurDefaultPath = selected.enhancedMinotaurDefaultPath;
    return loadMM8SessionResourceBundle(GameTitle::MM8, inputs, files, rules, {});
}

GAME_TEST(MM8EnhancedMinotaur, StartupOptionFeedsOrdinaryCreationWithoutReplacingTheNativeMinotaur) {
    const bool enabled = mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8);
    // Independent original class tables remain the native baseline even with built-ins selected.
    EXPECT_EQ(engine->_mm8SessionResources->view().classForms->resolve(8).rules.hpBase, mm8::classRules().hpBase[8]);
    EXPECT_EQ(engine->_mm8SessionResources->view().classForms->resolve(8).rules.spPerLevel, mm8::classRules().spPerLevel[8]);
    for (const auto path : {mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
        const auto &catalog = *engine->_mm8SessionResources->view().classForms;
        const auto base = mm8::enhancedMinotaurClass(path, false);
        const auto lord = mm8::enhancedMinotaurClass(path, true);
        if (!enabled) {
            EXPECT_THROW(catalog.resolve(8, base.form), Exception);
            EXPECT_THROW(catalog.resolve(9, lord.form), Exception);
            continue;
        }
        EXPECT_TRUE(catalog.resolve(8, base.form).playerCreation);
        EXPECT_FALSE(catalog.resolve(9, lord.form).playerCreation);
        const auto choices = catalog.playerCreationForms();
        EXPECT_NE(std::ranges::find(choices, base), choices.end());
        EXPECT_EQ(std::ranges::find(choices, lord), choices.end());
        enhanced_minotaur_test::begin(game, path);
        const auto &hero = pParty->pCharacters[0];
        const auto &rules = mm8::characterClassForm(hero).rules;
        EXPECT_EQ(rules.hpBase, mm8::classRules().hpBase[8]);
        EXPECT_EQ(rules.hpPerLevel, mm8::classRules().hpPerLevel[8]);
        EXPECT_EQ(rules.spBase, mm8::classRules().spBase[2]);
        EXPECT_EQ(rules.spPerLevel, mm8::classRules().spPerLevel[2]);
        EXPECT_EQ(rules.manaAttribute, mm8::classRules().manaAttribute[2]);
        EXPECT_EQ(hero.mana, hero.GetMaxMana());
        EXPECT_GT(hero.GetMaxMana(), 0);
        enhanced_minotaur_test::finish(game);
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), base);
        EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_MINOTAUR);
    }
    if (!enabled) {
        enhanced_minotaur_test::begin(game, std::nullopt);
        EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
        enhanced_minotaur_test::finish(game);
        EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    }
}

GAME_TEST(MM8EnhancedMinotaur, ClassEquipmentLimitsHoldOnANonMinotaurBodyWhilePlateAndChainUseOrdinarySkills) {
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    enhanced_minotaur_test::begin(game, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
    for (int i = 0; i < 30 && pParty->pCharacters[0].uCurrentFace != 0; ++i) {
        game.pressGuiButton("PartyCreation_FacePrev");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].uCurrentFace, 0);
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]),
        mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false));
    enhanced_minotaur_test::finish(game);
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    const auto findItem = [](ItemType type, Skill skill = SKILL_INVALID) {
        for (ItemId id : pItemTable->items.indices()) {
            const auto &item = pItemTable->items[id];
            if (std::to_underlying(id) >= 1 && std::to_underlying(id) <= 802 && item.type == type && (skill == SKILL_INVALID || item.skill == skill))
                return id;
        }
        return ITEM_NULL;
    };
    Character &hero = pParty->pCharacters[0];
    for (ItemType type : {ITEM_TYPE_HELMET, ITEM_TYPE_BOOTS, ITEM_TYPE_SHIELD}) {
        SCOPED_TRACE(std::to_underlying(type));
        ASSERT_TRUE(mm8::canWearByAppearance(hero.uCurrentFace, type)); // The body itself would permit this slot.
        const ItemId id = findItem(type);
        ASSERT_NE(id, ITEM_NULL);
        Item item;
        mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
        pParty->setHoldingItem(item); // Declared item fixture, not natural acquisition.
        const auto held = captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(id));
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
        game.tick();
        EXPECT_EQ(captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(id)), held);
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(id));
        pParty->takeHoldingItem();
    }
    for (Skill skill : {SKILL_PLATE, SKILL_CHAIN}) {
        const ItemId id = findItem(ITEM_TYPE_ARMOUR, skill);
        ASSERT_NE(id, ITEM_NULL);
        hero.setSkillValue(skill, CombinedSkillValue::novice()); // Learned-skill fixture, ordinary equip input follows.
        Item item;
        mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
        pParty->setHoldingItem(item);
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
        game.tick();
        ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_ARMOUR));
        EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, id);
        if (pParty->pPickedItem.itemId != ITEM_NULL) {
            const Item old = pParty->takeHoldingItem();
            ASSERT_TRUE(hero.inventory.tryAdd(old));
        }
    }
}

GAME_TEST(MM8EnhancedMinotaur, ActualNativeMinotaurQuestPromotesMixedLightAndDarkBodiesToTheirMatchingLords) {
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    enhanced_minotaur_test::begin(game, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
    enhanced_minotaur_test::finish(game);
    ASSERT_NE(engine->_mm8SessionResources->promotionQuestBindings(), nullptr);
    constexpr std::array<size_t, 5> order = {0, 7, 12, 28, 49};
    const std::array<mm8::ClassFormIdentity, 5> identities = {
        mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false),
        mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK, false),
        mm8::ClassFormIdentity{4, std::nullopt},
        mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, true),
        mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK, false)};
    game.runGameRoutine([&] {
        for (size_t i = 0; i < order.size(); ++i) {
            Character &body = pParty->pCharacters.rosterAt(order[i]);
            body.classType = *mm8::engineClass(identities[i].nativeShadow);
            body.mm8ClassForm = identities[i].form;
            body.inventory.clear();
            body.health = 17 + i;
            body.mana = 3 + i;
            body.uSkillPoints = 20 + i;
            body.experience = 1000 + i;
            body._achievedAwardsBits.reset(minotaur_test::promotedAward);
            body._achievedAwardsBits.reset(minotaur_test::minotaurHonoraryAward);
        }
        pParty->pCharacters.setActiveRosterIds(order);
        pParty->setActiveCharacterIndex(0);
        pParty->_questBits.reset(minotaur_test::completedQuest);
        for (size_t slot = 0; slot < order.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        minotaur_test::giveItem(order[0]);
        minotaur_test::giveItem(order[0], minotaur_test::secondQuestItem);
    }); // Class/quest/item prerequisites are declared fixtures, not natural campaign acquisition.
    minotaur_test::openInitial(game);
    const auto before = minotaur_test::subjects();
    const auto gold = pParty->GetGold();
    const auto time = pParty->GetPlayingTime();
    minotaur_test::choose(game, minotaur_test::initialEvent);
    for (size_t i = 0; i < order.size(); ++i) {
        const bool promote = i == 0 || i == 1 || i == 4;
        const auto expected = promote ? mm8::enhancedMinotaurClass(i == 0 ? mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT :
            mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK, true) : identities[i];
        minotaur_test::expectSubject(order[i], before[order[i]], expected, promote ? 35000 : 25000, promote, !promote);
    }
    EXPECT_EQ(minotaur_test::countItems(), 0);
    EXPECT_EQ(minotaur_test::countItems(minotaur_test::secondQuestItem), 0);
    EXPECT_TRUE(pParty->_questBits[minotaur_test::completedQuest]);
    EXPECT_FALSE(pParty->_questBits[minotaur_test::activeQuest]);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pNPCStats->pNPCData[minotaur_test::npcId].dialogue_1_evt_id, minotaur_test::followupEvent);
}

GAME_TEST(MM8EnhancedMinotaur, BothMinotaurFacesStayWithEitherChosenPath) {
    // Either Minotaur face can be picked for the Light or the Dark path, and the created hero keeps both choices.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    for (const auto path : {mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
        for (int face : {20, 21}) { // The native Minotaur faces.
            SCOPED_TRACE(path == mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
            SCOPED_TRACE(face);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::begin(game, path));
            auto identityTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters[0]); });
            auto faceTape = tapes.custom([] { return pParty->pCharacters[0].uCurrentFace; });
            test.startTaping();
            game.tick(); // Record the initial state.
            for (int i = 0; i < 64 && pParty->pCharacters[0].uCurrentFace != face; ++i) {
                game.pressGuiButton("PartyCreation_FaceNext");
                game.tick();
            }
            ASSERT_EQ(pParty->pCharacters[0].uCurrentFace, face);
            ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::finish(game));
            test.stopTaping();
            EXPECT_EQ(identityTape, tape(mm8::enhancedMinotaurClass(path, false)));
            EXPECT_EQ(faceTape.back(), face);
            EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_MINOTAUR);
        }
    }
}

GAME_TEST(MM8EnhancedMinotaur, NativeMinotaurRecruitJoinsWithFullSpellPointsAndKeepsItsPathAtTheInn) {
    // A native Minotaur recruit joined below its Enhanced Minotaur SP maximum, because new game filled it as a native Minotaur.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    ASSERT_TRUE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath)
        << engine->_mm8SessionResources->enhancedMinotaurRefusalReason().value_or("no refusal was recorded");
    const auto path = *engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    enhanced_minotaur_test::begin(game, std::nullopt);
    enhanced_minotaur_test::finish(game);
    engine->config->debug.NoDamage.setValue(true); // Isolates the out02 placement from its monsters.
    auto rosterTape = tapes.custom(&rosterIds);
    auto heroTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)); });
    auto recruitTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters.rosterAt(nativeRecruit)); });
    auto manaTape = tapes.custom([] { return pParty->pCharacters.rosterAt(nativeRecruit).mana; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(hireNativeRecruit(game));
    enterInn(game, "out02.odm");
    dismissAtInn(game, 1);
    hireAtInn(game, pParty->pCharacters.rosterAt(nativeRecruit).name);
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game));
    test.stopTaping();
    EXPECT_EQ(rosterTape, tape(std::vector<size_t>{0}, std::vector<size_t>{0, nativeRecruit}, std::vector<size_t>{0},
        std::vector<size_t>{0, nativeRecruit}));
    EXPECT_EQ(heroTape, tape(mm8::enhancedMinotaurClass(path, false)));
    EXPECT_EQ(recruitTape, tape(mm8::enhancedMinotaurClass(path, false)));
    EXPECT_EQ(manaTape, tape(pParty->pCharacters.rosterAt(nativeRecruit).GetMaxMana()));
}

GAME_TEST(MM8EnhancedMinotaur, NativeClassCustomRecruitJoinsWithFullSpellPointsAndKeepsItsPathAtTheInn) {
    // A recruits.json Minotaur with the native class joined with a native Minotaur's SP inside an Enhanced Minotaur form.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    ASSERT_TRUE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath)
        << engine->_mm8SessionResources->enhancedMinotaurRefusalReason().value_or("no refusal was recorded");
    const auto path = *engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    game.goToMainMenu();
    auto replacement = nativeMinotaurRecruitResources();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    enhanced_minotaur_test::begin(game, std::nullopt);
    enhanced_minotaur_test::finish(game);
    const auto bull = pParty->pCharacters.mm8RosterForInstance("test.extra:bull");
    ASSERT_TRUE(bull);
    const size_t roster = *bull;
    auto rosterTape = tapes.custom(&rosterIds);
    auto recruitTape = tapes.custom([roster] { return mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster)); });
    auto manaTape = tapes.custom([roster] { return pParty->pCharacters.rosterAt(roster).mana; });
    test.startTaping();
    enterInn(game, "out01.odm");
    hireAtInn(game, "Extra Minotaur");
    dismissAtInn(game, 1);
    hireAtInn(game, "Extra Minotaur");
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game));
    test.stopTaping();
    EXPECT_EQ(rosterTape, tape(std::vector<size_t>{0}, std::vector<size_t>{0, roster}, std::vector<size_t>{0},
        std::vector<size_t>{0, roster}));
    EXPECT_EQ(recruitTape, tape(mm8::enhancedMinotaurClass(path, false)));
    EXPECT_EQ(manaTape, tape(pParty->pCharacters.rosterAt(roster).GetMaxMana()));
}

GAME_TEST(MM8EnhancedMinotaur, CreationClassArrowOffersEveryStartingClassAndMovesToItsPortrait) {
    // The class arrow offered only the face's own class and the two Minotaur paths, and a Minotaur kept the Knight portrait.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    ASSERT_TRUE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
    const auto path = *engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    using Path = mm8::EnhancedMinotaurPath;
    const auto other = path == Path::MINOTAUR_PATH_LIGHT ? Path::MINOTAUR_PATH_DARK : Path::MINOTAUR_PATH_LIGHT;
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    auto classTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)); });
    auto faceTape = tapes.custom([] { return pParty->pCharacters.rosterAt(0).uCurrentFace; });
    test.startTaping();
    for (int i = 0; i < 8; ++i) {
        game.pressGuiButton("PartyCreation_ClassNext");
        game.tick();
    }
    using Identity = mm8::ClassFormIdentity;
    EXPECT_EQ(classTape, tape(Identity{2, std::nullopt}, Identity{0, std::nullopt}, Identity{12, std::nullopt},
        Identity{10, std::nullopt}, mm8::enhancedMinotaurClass(path, false), mm8::enhancedMinotaurClass(other, false),
        Identity{6, std::nullopt}, Identity{4, std::nullopt}));
    EXPECT_EQ(faceTape, tape(4, 8, 12, 16, 20, 22, 0)); // The first native face of each class.
}
