#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DragoonTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "NativeSaveProfileForTest.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Objects/Actor.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace dt = dragoon_test;

namespace {
bool enabled() {
    if (mm8::mods::dragoonClassEnabled(GameTitle::MM8))
        return true;
    EXPECT_THROW(engine->_mm8SessionResources->view().classForms->resolve(4, mm8::dragoonClass(false).form), Exception);
    return false; // Disabled baseline is an explicit refusal; positive provider cases require the startup opt-in.
}

bool classChoiceShown() {
    return std::ranges::any_of(lWindowList, [](GUIWindow *window) {
        return std::ranges::contains(window->vButtons, "PartyCreation_ClassNext", &GUIButton::id);
    });
}

void browseKnightClasses(EngineController &game) {
    // Steps a new Knight hero through every class choice party creation offers.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    if (!classChoiceShown())
        return; // Party creation shows no class arrows while no class form beyond the native ones is registered.
    const size_t limit = engine->_mm8SessionResources->view().classForms->playerCreationForms().size() + mm8::kClassCount + 1;
    for (size_t i = 0; i < limit; ++i) {
        game.pressGuiButton("PartyCreation_ClassNext");
        game.tick();
    }
}
} // namespace

GAME_TEST(MM8Dragoon, NativeCreationGrantsSpearAirAndSelectedWaterWhileLowIntellectFloorNeverRefillsDepletion) {
    if (!enabled())
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    for (bool water : {false, true}) {
        SCOPED_TRACE(water);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(dt::begin(game));
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_SPEAR), CombinedSkillValue::novice());
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_AIR), CombinedSkillValue::novice());
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_WATER), CombinedSkillValue::none());
        EXPECT_EQ(pParty->pCharacters[0].maxSkillMastery(SKILL_FIRE), MASTERY_NONE);
        ASSERT_NO_FATAL_FAILURE(dt::finish(game, water));
        auto &hero = pParty->pCharacters[0];
        EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(false));
        EXPECT_EQ(localization->className(hero), "Dragoon");
        EXPECT_EQ(hero.getSkillValue(SKILL_SPEAR), CombinedSkillValue::novice());
        EXPECT_EQ(hero.getSkillValue(SKILL_AIR), CombinedSkillValue::novice());
        EXPECT_EQ(hero.getSkillValue(SKILL_PLATE), CombinedSkillValue::novice());
        EXPECT_EQ(hero.getSkillValue(SKILL_WATER), water ? CombinedSkillValue::novice() : CombinedSkillValue::none());
        EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue::none());
        EXPECT_TRUE(hero.knowsSpell(SPELL_AIR_WIZARD_EYE));
        EXPECT_FALSE(hero.knowsSpell(SPELL_AIR_FEATHER_FALL));
        EXPECT_EQ(hero.knowsSpell(SPELL_WATER_AWAKEN), water);
        EXPECT_FALSE(hero.knowsSpell(SPELL_WATER_POISON_SPRAY));
        for (int native = 1; native <= 11; ++native)
            EXPECT_FALSE(hero.knowsSpell(*mm8::engineSpell(native)));
        // Native dispatch gives an unread book for the next spell, rather than granting all book ownership as spells.
        EXPECT_TRUE(hero.inventory.find(static_cast<ItemId>(412)));
        EXPECT_EQ(static_cast<bool>(hero.inventory.find(static_cast<ItemId>(423))), water);
        ASSERT_NO_FATAL_FAILURE(dt::equipStartingSpearAndPlate(game));
        // Declared low-stat/depletion fixture isolates the maximum-SP policy. Native creation only permits base-2.
        hero._stats[ATTRIBUTE_INTELLIGENCE] = 2;
        hero.mana = 0;
        EXPECT_EQ(hero.GetMaxMana(), 5);
        game.goToInventory(0);
        game.tick();
        EXPECT_EQ(hero.mana, 0);
        EXPECT_EQ(hero.GetMaxMana(), 5);
        game.goToGame();
        game.pressGuiButton("Game_CastSpell");
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        game.pressGuiButton("SpellBook_School1");
        game.tick();
        EXPECT_EQ(hero.mana, 0);
        game.pressGuiButton("SpellBook_Exit");
        game.tick();
        EXPECT_EQ(hero.mana, 0);
        EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(false));
    }
}

GAME_TEST(MM8Dragoon, NativeGuildPaymentsLearnWaterAndConsumeOnlyNewlyPurchasedAirAndWaterBooksBeforeCasting) {
    if (!enabled())
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    ASSERT_NO_FATAL_FAILURE(dt::create(game));
    ASSERT_NO_FATAL_FAILURE(dt::learnWater(game));
    ASSERT_NO_FATAL_FAILURE(dt::buyAndLearn(game, SKILL_AIR, dt::airSpellNumber));
    ASSERT_NO_FATAL_FAILURE(dt::buyAndLearn(game, SKILL_WATER, dt::waterSpellNumber));
    auto &hero = pParty->pCharacters[0];
    hero.mana = 200; // Explicit reserve for two cost/effect transactions, not rest or level-up evidence.
    ASSERT_NO_FATAL_FAILURE(dt::cast(game, dt::airSpellNumber));
    ASSERT_NO_FATAL_FAILURE(dt::cast(game, dt::waterSpellNumber));
    EXPECT_EQ(hero.getSkillValue(SKILL_AIR), CombinedSkillValue::novice());
    EXPECT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue::novice());
    EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(false));
}

GAME_TEST(MM8Dragoon, NativeKnightPromotionUnlocksPaidGrandmastersWithoutTeachingAReplacedRecipient) {
    if (!enabled())
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    ASSERT_NO_FATAL_FAILURE(dt::create(game));
    ASSERT_NO_FATAL_FAILURE(dt::learnWater(game));
    const std::array skills = {SKILL_SPEAR, SKILL_AIR, SKILL_WATER};
    pParty->SetGold(100000);
    for (Skill skill : skills) {
        const auto before = pParty->pCharacters[0].getSkillValue(skill);
        const auto gold = pParty->GetGold();
        ASSERT_NO_FATAL_FAILURE(dt::askTeacher(game, skill));
        EXPECT_EQ(dt::learnLabel(), localization->format(LSTR_YOU_HAVE_TO_BE_PROMOTED_TO_S_TO_LEARN, "Dragon Knight"));
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), before);
        game.goToGame();
    }
    pParty->pCharacters[0].mana = 0;
    ASSERT_NO_FATAL_FAILURE(dt::promoteNativeKnight(game));
    EXPECT_EQ(pParty->pCharacters[0].mana, 0);
    EXPECT_EQ(localization->className(pParty->pCharacters[0]), "Dragon Knight");
    for (Skill skill : skills) {
        // Legal promoted prerequisites are declared: the actual GM lesson below remains paid native teacher input.
        pParty->pCharacters[0].setSkillValue(skill, CombinedSkillValue(10, MASTERY_MASTER));
        const int fee = mm8::masteryTrainingRules().fees[*mm8::nativeSkill(skill)][2];
        ASSERT_GT(fee, 0);
        pParty->SetGold(fee - 1);
        ASSERT_NO_FATAL_FAILURE(dt::askTeacher(game, skill));
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        EXPECT_EQ(pParty->GetGold(), fee - 1);
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
        game.goToGame();
        pParty->SetGold(fee);
        ASSERT_NO_FATAL_FAILURE(dt::askTeacher(game, skill));
        if (skill == SKILL_SPEAR) {
            pack_test::setOrder(std::array<size_t, 1>{2}, 0); // Declared occupancy change after an actual drawn quote.
            const auto replacement = pParty->pCharacters[0].getSkillValue(skill);
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->GetGold(), fee);
            EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), replacement);
            EXPECT_EQ(pParty->pCharacters.rosterAt(0).getSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
            game.goToGame();
            pack_test::setOrder(std::array<size_t, 1>{0}, 0);
            ASSERT_NO_FATAL_FAILURE(dt::askTeacher(game, skill));
        }
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(true));
        EXPECT_EQ(pParty->pCharacters[0].mana, 0);
        game.goToGame();
    }
}

GAME_TEST(MM8Dragoon, OriginalKnightRewardPromotesRegisteredAndNativeSubjectsWhileHonoraryAndRepeatBranchesKeepTheirClasses) {
    if (!enabled())
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    ASSERT_NO_FATAL_FAILURE(dt::create(game));
    // Explicit mixed native occupancy/identities, not recruitment. The Dragoon hero is the actually created body.
    game.runGameRoutine([] {
        std::array<mm8::CharacterClassTransitionRequest, 2> requests;
        for (size_t i = 0; i < requests.size(); ++i) {
            const size_t roster = i + 2;
            requests[i] = {pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
                mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster)),
                {*mm8::nativeClass(i == 0 ? CLASS_MM8_KNIGHT : CLASS_MM8_CLERIC), std::nullopt}};
        }
        auto assignments = mm8::prepareNativeCharacterClassAssignments(requests);
        ASSERT_TRUE(assignments.commit());
        pack_test::setOrder(std::array<size_t, 3>{0, 2, 3}, 0);
        for (auto &body : pParty->pCharacters) {
            body._achievedAwardsBits.reset(promotionAward);
            body._achievedAwardsBits.reset(honoraryAward);
        }
    });
    const auto knightXp = pParty->pCharacters[1].experience;
    const auto clericXp = pParty->pCharacters[2].experience;
    ASSERT_NO_FATAL_FAILURE(dt::promoteNativeKnight(game));
    EXPECT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_CHAMPION);
    EXPECT_FALSE(pParty->pCharacters[1].mm8ClassForm);
    EXPECT_EQ(pParty->pCharacters[1].experience, knightXp + 50000);
    EXPECT_TRUE(pParty->pCharacters[1]._achievedAwardsBits[promotionAward]);
    EXPECT_EQ(pParty->pCharacters[2].classType, CLASS_MM8_CLERIC);
    EXPECT_FALSE(pParty->pCharacters[2].mm8ClassForm);
    EXPECT_EQ(pParty->pCharacters[2].experience, clericXp + 35000);
    EXPECT_TRUE(pParty->pCharacters[2]._achievedAwardsBits[honoraryAward]);
    std::array<uint64_t, 3> experience;
    for (size_t slot = 0; slot < experience.size(); ++slot)
        experience[slot] = pParty->pCharacters[slot].experience;
    for (int repeat = 0; repeat < 2; ++repeat) {
        enterAuthoredPromotionHouse(game);
        pressPromotionChoice(game, recurringPromotionTopic);
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(true));
        EXPECT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_CHAMPION);
        EXPECT_EQ(pParty->pCharacters[2].classType, CLASS_MM8_CLERIC);
        for (size_t slot = 0; slot < experience.size(); ++slot)
            EXPECT_EQ(pParty->pCharacters[slot].experience, experience[slot]);
        EXPECT_EQ(countPromotionItems(), 0);
        game.goToGame();
    }
}

GAME_TEST(MM8Dragoon, CreatedSpearAndPlateSupportAttackInputAndAuthoredTempleRoundTripWithoutLosingLearnedState) {
    if (!enabled())
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    ASSERT_NO_FATAL_FAILURE(dt::create(game));
    const Vec3f openingPosition = pParty->pos;
    ASSERT_NO_FATAL_FAILURE(dt::learnWater(game));
    ASSERT_NO_FATAL_FAILURE(dt::buyAndLearn(game, SKILL_WATER, dt::waterSpellNumber));
    ASSERT_NO_FATAL_FAILURE(dt::equipStartingSpearAndPlate(game));
    game.teleportTo(engine->_currentLoadedMapId, openingPosition, 0); // Explicit open-area encounter placement.
    auto &hero = pParty->pCharacters[0];
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Declared isolated encounter, not natural monster acquisition/combat progression.
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *dummy = game.spawnMonster(pParty->pos + forward * 300, static_cast<MonsterId>(4), SPAWN_DUMMY);
    ASSERT_NE(dummy, nullptr);
    const int target = dummy->id;
    dummy->hp = 1;
    dummy->monsterInfo.hp = 1;
    dummy->monsterInfo.ac = 0;
    const auto mana = hero.mana;
    auto messages = tapes.uiMessages();
    auto recovery = charTapes.isRecovering(0);
    test.startTaping();
    for (int attempt = 0; attempt < 300 && !pActors[target].IsNotAlive(); ++attempt) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_TRUE(pActors[target].IsNotAlive());
    EXPECT_CONTAINS(messages.flatten(), UIMSG_Attack);
    EXPECT_CONTAINS(recovery, true);
    EXPECT_EQ(hero.mana, mana); // Physical attack has no unsolicited elemental/mana packet.
    const auto spear = hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId;
    const auto plate = hero.inventory.entry(ITEM_SLOT_ARMOUR)->itemId;
    const auto water = hero.getSkillValue(SKILL_WATER);
    ASSERT_TRUE(hero.knowsSpell(SPELL_WATER_PROTECTION_FROM_WATER));
    const auto island = engine->_currentLoadedMapId;
    travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")); // Original authored face and confirmation.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    travelToNativeMap(game, 501, island);
    EXPECT_EQ(engine->_currentLoadedMapId, island);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(false));
    EXPECT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_WATER), water);
    EXPECT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_WATER_PROTECTION_FROM_WATER));
    EXPECT_EQ(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, spear);
    EXPECT_EQ(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR)->itemId, plate);
}

GAME_TEST(MM8Dragoon, SaveThatFailsLateInItsRestoreLeavesTheClassOff) {
    // A Dragoon save that failed after loading had begun left the Dragoon option on, so the next new game offered the class.
    if (mm8::mods::dragoonClassEnabled(GameTitle::MM8))
        GTEST_SKIP() << "Requires ENROTH_MM8_DRAGOON_CLASS=0 at startup";
    NativeSaveProfileForTest profile;
    const MM8SessionResourceBundle *startup = engine->_mm8SessionResources.get();
    std::unique_ptr<MM8SessionResourceBundle> parked;
    ScopeGuard restore([&] {
        game.goToMainMenu();
        mm8::testing::setRestoreCompletionCheckpoint({});
        mm8::mods::setDragoonClassAdopted(false);
        if (parked)
            engine->_mm8SessionResources = std::move(parked);
        else if (engine->_mm8SessionResources.get() != startup)
            std::swap(engine->_mm8SessionResources, engine->_mm8StandbySessionResources);
    });
    // The save comes from a session that had the class, as one that loaded a Dragoon save has until it exits.
    parked = std::exchange(engine->_mm8SessionResources, engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_INCLUDED));
    mm8::mods::setDragoonClassAdopted(true);
    ASSERT_NO_FATAL_FAILURE(dt::begin(game));
    ASSERT_NO_FATAL_FAILURE(dt::finish(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    game.goToMainMenu();
    engine->_mm8SessionResources = std::move(parked);
    mm8::mods::setDragoonClassAdopted(false);
    bool failed = false;
    game.runGameRoutine([&] {
        mm8::testing::setRestoreCompletionCheckpoint([&] {
            failed = true;
            throw Exception("Declared failure after the restored world was built");
        });
    });

    auto option = tapes.custom([] { return mm8::mods::dragoonClassEnabled(GameTitle::MM8); });
    auto classes = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters[0]); });
    auto choice = tapes.custom(classChoiceShown);
    test.startTaping();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    const auto &slots = saveLoadMenu()->slots();
    const auto slot = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(slot, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    for (int frame = 0; frame < 600 && (!failed || GetCurrentMenuID() != MENU_MAIN); ++frame)
        game.tick();
    ASSERT_TRUE(failed);
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    ASSERT_NO_FATAL_FAILURE(browseKnightClasses(game));
    test.stopTaping();
    EXPECT_EQ(option, tape(false));
    EXPECT_EQ(choice, tape(false));
    EXPECT_MISSES(classes, mm8::dragoonClass(false));

    game.runGameRoutine([] { mm8::testing::setRestoreCompletionCheckpoint({}); });
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(false));
    EXPECT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
}

GAME_TEST(MM8Dragoon, DISABLED_CreationAndEquipmentCapture) {
    ASSERT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_DRAGOON_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](const char *suffix) {
        const auto path = fmt::format("{}-{}.png", stem, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        if (current_screen_type == SCREEN_PARTY_CREATION) {
            ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
            ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_PARTY_CREATION);
            RgbaImage frame;
            game.runGameRoutine([&] {
                // Creation has its own draw loop. Gameplay HUD textures do not exist before entering the world.
                render->BeginScene2D();
                render->ClearTarget(Color(0, 0, 0));
                pGUIWindow_CurrentMenu->Update();
                render->flushAndScale();
                frame = render->MakeFullScreenshot();
                for (Color &pixel : frame.pixels())
                    pixel.a = 255;
            });
            writeOffscreenCapture(path.c_str(), frame);
        } else {
            writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
        }
    };
    ASSERT_NO_FATAL_FAILURE(dt::begin(game));
    capture("creation");
    ASSERT_NO_FATAL_FAILURE(dt::finish(game, true));
    ASSERT_NO_FATAL_FAILURE(dt::equipStartingSpearAndPlate(game));
    game.goToInventory(0);
    capture("equipment");
}
