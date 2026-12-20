#include <array>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8PassiveEffectsTestHelpers.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/SaveLoad.h"

namespace {
void expectWait(EngineController &game, int hp, int sp) {
    auto &hero = pParty->pCharacters[0];
    hero.health = 20;
    hero.mana = 0; // Declared depletion before the real wait transaction.
    const auto raw = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
    EXPECT_EQ(hero.health, 20 + hp);
    EXPECT_EQ(hero.mana, sp);
    EXPECT_EQ(ore_test::ownedItems(*pParty), raw);
}

void bodyRegeneration(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_BODY), MASTERY_EXPERT);
    hero.setSkillValue(SKILL_BODY, CombinedSkillValue(4, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_BODY_REGENERATION); // Declared learned-book prerequisite, not a natural acquisition claim.
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    ASSERT_EQ(hero.getActualSkillValue(SKILL_BODY), CombinedSkillValue(4, MASTERY_EXPERT));
    hero.mana = hero.GetMaxMana();
    const int mana = hero.mana;
    const Time before = pParty->GetPlayingTime();
    game.castSpell(0, SPELL_BODY_REGENERATION);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick(2);
    EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_BODY_REGENERATION].mana_per_skill[MASTERY_EXPERT]);
    ASSERT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Active());
    const auto &buff = hero.pCharacterBuffs[CHARACTER_BUFF_REGENERATION];
    EXPECT_EQ(buff.skillMastery, MASTERY_EXPERT);
    EXPECT_EQ(buff.power, 2); // MM8 Body Regeneration uses mastery1/2/3/4, independently of rank4.
    EXPECT_GE(buff.expireTime, before + Duration::fromHours(4));
    EXPECT_LE(buff.expireTime, pParty->GetPlayingTime() + Duration::fromHours(4));
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}
} // namespace

GAME_TEST(MM8Regeneration, PaidNativeSkillAndOrdinaryEquipmentReachFiveMinuteResourceTicks) {
    ASSERT_NO_FATAL_FAILURE(passive_test::createPaidRegenerator(game));
    auto &hero = pParty->pCharacters[0];
    ASSERT_NO_FATAL_FAILURE(expectWait(game, 1, 0));
    for (int id : {509, 520, 513, 535}) {
        SCOPED_TRACE(id);
        hero.inventory.clear();
        ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(static_cast<ItemId>(id))));
        ASSERT_NO_FATAL_FAILURE(expectWait(game, 1, 0)); // Backpack never contributes.
        hero.inventory.clear();
        ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(id))));
        ASSERT_NO_FATAL_FAILURE(expectWait(game, id == 509 || id == 520 ? 2 : 1, id == 513 ? 1 : 0));
        hero.inventory.find(static_cast<ItemId>(id))->SetBroken();
        ASSERT_NO_FATAL_FAILURE(expectWait(game, 1, 0));
    }
    hero.inventory.clear();
    for (int id : {509, 520, 513})
        ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(id))));
    ASSERT_NO_FATAL_FAILURE(bodyRegeneration(game));
    for (bool stacking : {false, true}) {
        engine->config->gameplay.RegenStacking.setValue(stacking);
        ASSERT_NO_FATAL_FAILURE(expectWait(game, stacking ? 5 : 4, 1)); // Skill1 + Expert spell2 + one/two equipment HP sources.
    }
}

GAME_TEST(MM8Regeneration, NativeMasteryHealingIsIndependentOfRankOnTheLegalPromotedTroll) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_TROLL));
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uLevel = 40;
    game.runGameRoutine([&] {
        const auto source = mm8::characterClassIdentity(hero);
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {7, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(promotion.commit()); // Explicit checked War Troll promotion prerequisite, not native quest evidence.
    });
    ASSERT_EQ(hero.classType, CLASS_MM8_WAR_TROLL);
    ASSERT_EQ(hero.maxSkillMastery(SKILL_REGENERATION), MASTERY_GRANDMASTER);
    for (auto mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int rank : {10, 60}) {
            hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue(rank, mastery)); // Declared training prerequisite.
            ASSERT_NO_FATAL_FAILURE(expectWait(game, static_cast<int>(mastery), 0));
        }
}

GAME_TEST(MM8Regeneration, TerminalHpAndSpHaveDistinctNativeGatesWhileInactiveAndOverflowOwnersStaySeparate) {
    ASSERT_NO_FATAL_FAILURE(passive_test::createPaidRegenerator(game));
    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(520))));
    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(513))));
    ASSERT_NO_FATAL_FAILURE(bodyRegeneration(game));
    ASSERT_NO_FATAL_FAILURE(passive_test::addHealthyWitness());
    auto &hero = pParty->pCharacters[0];
    for (auto terminal : {CONDITION_DEAD, CONDITION_ERADICATED}) {
        hero.conditions = {};
        hero.conditions.set(terminal, pParty->GetPlayingTime()); // Declared terminal-state fixture with a healthy second body.
        hero.health = 0;
        hero.mana = 0;
        const auto items = ore_test::ownedItems(*pParty);
        ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
        EXPECT_TRUE(hero.conditions.has(terminal));
        EXPECT_EQ(hero.health, 0);
        EXPECT_EQ(hero.mana, 1); // Native493EDE does not reuse the HP dead/eradicated guard.
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    }
    hero.conditions = {};
    hero.health = -1;
    hero.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
    ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
    EXPECT_EQ(hero.health, 3); // Starting-1 + item1 + skill1 + Expert spell2.
    EXPECT_FALSE(hero.conditions.has(CONDITION_UNCONSCIOUS));
    hero.health = hero.GetMaxHealth() + 20;
    hero.mana = hero.GetMaxMana() + 20;
    engine->config->gameplay.RegenKeepsOverflow.setValue(true);
    ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
    EXPECT_EQ(hero.health, hero.GetMaxHealth() + 20);
    EXPECT_EQ(hero.mana, hero.GetMaxMana() + 20);
    engine->config->gameplay.RegenKeepsOverflow.setValue(false);
    ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
    pack_test::setOrder(std::array<size_t, 1>{4}, 0); // Explicit inactive-retained owner fixture, not dismissal evidence.
    auto &inactive = pParty->pCharacters.rosterAt(0);
    inactive.health = 20;
    inactive.mana = 0;
    ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
    EXPECT_EQ(inactive.health, 20);
    EXPECT_EQ(inactive.mana, 0);
}

GAME_TEST(MM8Regeneration, EveryNativeFormWaitsWithoutHealingWhenNoRegenerationSourceIsActive) {
    // Native regeneration comes from learned skill, functional equipment and the Body spell.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_KNIGHT));
    game.goToGame();
    autoSave();
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    auto &hero = pParty->pCharacters[0];
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        hero.classType = *mm8::engineClass(cls);
        hero.mm8ClassForm.reset();
        hero.uLevel = 20;
        hero.conditions.resetAll();
        hero.inventory.clear();
        hero.pCharacterBuffs.fill(SpellBuff{});
        hero.mm8CharacterBuffs.fill(SpellBuff{});
        pParty->pPartyBuffs.fill(SpellBuff{});
        hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        hero.health = 20;
        hero.mana = 0;
        auto resources = tapes.custom([] {
            const auto &body = pParty->pCharacters[0];
            return std::tuple{body.health, body.mana};
        });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
        test.stopTaping();
        EXPECT_EQ(resources, tape(std::tuple{20, 0}));
    }
    ::testing::Test::RecordProperty("native_forms", 16);
    ::testing::Test::RecordProperty("actual_five_minute_waits", 16);
}
