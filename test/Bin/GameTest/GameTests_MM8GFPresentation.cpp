#include <array>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8GFPresentationTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace gt = gf_mm8_test;

GAME_TEST(MM8GFPresentation, CompositeEnchantmentsReachActualMeleeDamageWithoutLosingTheirOtherBonuses) {
    const bool old = engine->config->gameplay.FixMM8CompositeEnchantmentDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8CompositeEnchantmentDamage.setValue(old));
    struct Case { ItemEnchantment enchantment; bool fixed; int state; bool immune; };
    const std::array cases = {
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 0, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 0, false},
        Case{ITEM_ENCHANTMENT_ASSASINS, false, 0, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, false, 0, false},
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 0, true}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 0, true},
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 1, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 2, false}};
    for (const auto &sample : cases) {
        SCOPED_TRACE(fmt::format("enchantment{} fixed{} state{} immune{}", std::to_underlying(sample.enchantment),
            sample.fixed, sample.state, sample.immune));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(gt::create(game, CLASS_MM8_DARK_ELF));
        engine->config->gameplay.FixMM8CompositeEnchantmentDamage.setValue(sample.fixed);
        auto &hero = pParty->pCharacters[0];
        ASSERT_GE(hero.maxSkillMastery(SKILL_SWORD), MASTERY_NOVICE);
        ASSERT_GE(hero.maxSkillMastery(SKILL_TRAP_DISARM), MASTERY_NOVICE);
        hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
        hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue::novice());
        hero._stats[ATTRIBUTE_ACCURACY] = 30000; // Declared accurate combat fixture, not stat progression.
        hero.sACModifier = 10; // Declared positive AC fixture keeps the native zero clamp outside this bonus comparison.
        const int disarm = hero.getActualSkillValue(SKILL_TRAP_DISARM).level();
        const int armor = hero.GetActualAC();
        const int itemArmor = hero.GetItemsBonus(ATTRIBUTE_AC_BONUS);
        ASSERT_GT(armor, 0);
        const int owner = gt::weapon(sample.enchantment);
        if (sample.state != 2)
            ASSERT_NO_FATAL_FAILURE(gt::equip(game, owner));
        if (sample.state == 1)
            hero.inventory.entry(owner)->flags |= ITEM_BROKEN; // Declared broken source; breaking acquisition belongs elsewhere.
        const bool functional = sample.state == 0;
        EXPECT_EQ(hero.getActualSkillValue(SKILL_TRAP_DISARM).level(),
            disarm + (functional && sample.enchantment == ITEM_ENCHANTMENT_ASSASINS ? 2 : 0));
        const int armorDelta = functional && sample.enchantment == ITEM_ENCHANTMENT_BARBARIANS ? 5 : 0;
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_AC_BONUS), itemArmor + armorDelta);
        EXPECT_EQ(hero.GetActualAC(), armor + armorDelta);
        const auto weapon = ore_test::nativeItem(*hero.inventory.entry(owner));
        const int actor = gt::dummy(game, 150);
        pActors[actor].monsterInfo.resPhysical = 200; // Native 65000 immunity isolates the added damage packet.
        pActors[actor].monsterInfo.resBody = sample.immune ? 200 : 0;
        pActors[actor].monsterInfo.resWater = sample.immune ? 200 : 0;
        const bool addsDamage = sample.fixed && functional && !sample.immune;
        bool hit = false;
        for (int attempt = 0; attempt < (addsDamage ? 12 : 2); ++attempt) {
            ASSERT_NO_FATAL_FAILURE(gt::wait(game));
            game.pointMouseAtActor(actor);
            const int before = pActors[actor].hp;
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            EXPECT_GT(hero.timeToRecovery, 0_ticks);
            const int damage = before - pActors[actor].hp;
            if (!addsDamage) {
                EXPECT_EQ(damage, 0);
            } else if (damage) {
                hit = true;
                if (sample.enchantment == ITEM_ENCHANTMENT_ASSASINS) {
                    EXPECT_EQ(damage, 5);
                } else {
                    EXPECT_GE(damage, 6);
                    EXPECT_LE(damage, 8);
                }
                break;
            }
        }
        if (addsDamage)
            EXPECT_TRUE(hit);
        EXPECT_EQ(ore_test::nativeItem(*hero.inventory.entry(owner)), weapon);
    }
}

GAME_TEST(MM8GFPresentation, StatsUseOneNativeConditionWhilePortraitPriorityRemainsIndependent) {
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const bool old = engine->config->gameplay.AlternativeConditionPriorities.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AlternativeConditionPriorities.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (bool alternative : {true, false}) {
        engine->config->gameplay.AlternativeConditionPriorities.setValue(alternative);
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(gt::stats(game));
        EXPECT_EQ(pParty->pCharacters[0].GetMajorConditionIdx(), alternative ? CONDITION_WEAK : CONDITION_DISEASE_SEVERE);
        ASSERT_NO_FATAL_FAILURE(gt::expectStats(text.back()));
        EXPECT_EQ(pParty->pCharacters[0].GetActualMight(), 10);
    }
}

GAME_TEST(MM8GFPresentation, HeldMonsterInfoRevealsOnlyThePermittedResistanceRowsAndHonorsTheExistingPresentationSetting) {
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const bool old = engine->config->settings.ExtendedMonsterInfo.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.ExtendedMonsterInfo.setValue(old));
    const int actor = gt::identificationScene(game);
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (const auto sample : std::array{std::pair{MASTERY_NOVICE, true}, std::pair{MASTERY_GRANDMASTER, true},
                                      std::pair{MASTERY_GRANDMASTER, false}}) {
        ASSERT_NO_FATAL_FAILURE(gt::inspect(game, actor, sample.first, sample.second));
        const bool reveal = sample.first == MASTERY_GRANDMASTER;
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_FIRE,
            !reveal ? localization->str(LSTR_UNKNOWN_VALUE) : sample.second ? "37" : localization->str(LSTR_RESISTANT)));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_WATER,
            reveal ? localization->str(LSTR_NONE) : localization->str(LSTR_UNKNOWN_VALUE)));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_MIND,
            reveal ? localization->str(LSTR_IMMUNE) : localization->str(LSTR_UNKNOWN_VALUE)));
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

GAME_TEST(MM8GFPresentation, DISABLED_StatsConditionCapture) {
    const char *capture = std::getenv("ENROTH_MM8_GF_STATS_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(gt::create(game)); // World entered through ordinary creation before gameplay HUD rendering.
    const bool old = engine->config->gameplay.AlternativeConditionPriorities.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AlternativeConditionPriorities.setValue(old));
    engine->config->gameplay.AlternativeConditionPriorities.setValue(true);
    auto text = tapes.drawnTexts();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(gt::stats(game));
    ASSERT_NO_FATAL_FAILURE(gt::expectStats(text.back()));
    const auto frame = drawOffscreenGameFrame(game, true);
    EXPECT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(capture, frame);
}

GAME_TEST(MM8GFPresentation, DISABLED_IdentifyMonsterCapture) {
    const char *capture = std::getenv("ENROTH_MM8_GF_IDENTIFY_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const int actor = gt::identificationScene(game);
    const bool old = engine->config->settings.ExtendedMonsterInfo.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.ExtendedMonsterInfo.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    struct View { Mastery mastery; bool extended; const char *name; };
    for (const auto &view : std::array{View{MASTERY_NOVICE, true, "novice"}, View{MASTERY_GRANDMASTER, true, "gm-numbers"},
                                      View{MASTERY_GRANDMASTER, false, "gm-words"}}) {
        ASSERT_NO_FATAL_FAILURE(gt::inspect(game, actor, view.mastery, view.extended));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_FIRE, view.mastery != MASTERY_GRANDMASTER ?
            localization->str(LSTR_UNKNOWN_VALUE) : view.extended ? "37" : localization->str(LSTR_RESISTANT)));
        const auto frame = drawOffscreenGameFrame(game, true);
        EXPECT_EQ(frame.size(), Sizei(640, 480));
        const Path path = Path(capture).parent() / (std::string(Path(capture).stem()) + "-" + view.name + ".png");
        ASSERT_TRUE(isOffscreenCapturePath(path.str().c_str()));
        writeOffscreenCapture(path.str().c_str(), frame);
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}
