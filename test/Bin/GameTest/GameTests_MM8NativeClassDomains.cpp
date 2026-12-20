#include <array>
#include <string>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"

#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8Skills.h"
#include "GUI/UI/UICharacter.h"

static void neutralNativeBody(Character &hero, int nativeClass) {
    hero.classType = *mm8::engineClass(nativeClass);
    hero.mm8ClassForm.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    for (const auto &binding : mm8::resistanceStorageBindings()) {
        hero.*binding.base = 0;
        hero.*binding.bonus = 0;
    }
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero.sLevelModifier = 0;
    hero.sAgeModifier = 0;
    hero.uBirthYear = pParty->uCurrentYear - 20;
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        hero.setSkillValue(*mm8::engineSkill(skill), CombinedSkillValue::none());
}

GAME_TEST(MM8NativeClassDomains, SelectedCatalogMatchesEveryNativeFamilyFormAndCreationField) {
    // Every selected native class field retains the original executable identity and independent display metadata.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    const auto &exe = mm8::executable();
    const auto &catalog = *engine->_mm8SessionResources->view().classForms;
    ASSERT_EQ(catalog.nativeForms().size(), 16);
    auto &hero = pParty->pCharacters[0];
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        const Class id = *mm8::engineClass(cls);
        const auto &form = catalog.resolve(cls);
        const auto &rules = form.rules;
        EXPECT_EQ(mm8::nativeClass(id), cls);
        EXPECT_EQ(form.identity, (mm8::ClassFormIdentity{cls, std::nullopt}));
        EXPECT_FALSE(form.playerCreation);
        EXPECT_EQ(rules.name, localization->className(id));
        EXPECT_EQ(rules.description, localization->classDescription(id));
        EXPECT_FALSE(rules.name.empty());
        EXPECT_FALSE(rules.description.empty());
        EXPECT_EQ(rules.hpBase, exe.u8(0x4FF9EC + cls));
        EXPECT_EQ(rules.spBase, exe.u8(0x4FF9FC + cls));
        EXPECT_EQ(rules.hpPerLevel, exe.u8(0x4FFA0C + cls));
        EXPECT_EQ(rules.spPerLevel, exe.u8(0x4FFA1C + cls));
        EXPECT_EQ(std::to_underlying(rules.manaAttribute), exe.u8(0x48F6AE + cls));
        EXPECT_EQ(rules.minimumMana, 0);
        EXPECT_EQ(rules.trainingFactor, cls % 2 ? 2 : 1);
        for (int stat = 0; stat < 7; ++stat) {
            const auto &actual = rules.startingStats[stat];
            const unsigned address = 0x4FFA2C + (cls * 7 + stat) * 4;
            EXPECT_EQ(actual.base, exe.i8(address));
            EXPECT_EQ(actual.max, exe.i8(address + 1));
            EXPECT_EQ(actual.cost, exe.i8(address + 2));
            EXPECT_EQ(actual.gain, exe.i8(address + 3));
        }
        neutralNativeBody(hero, cls);
        for (int skill = 0; skill < 39; ++skill) {
            const Skill translated = *mm8::engineSkill(skill);
            EXPECT_EQ(mm8::nativeSkill(translated), skill);
            EXPECT_EQ(rules.startingSkills[skill], exe.u8(0x4FFBEC + cls / 2 * 39 + skill));
            const int cap = exe.u8(0x4FFD24 + cls * 39 + skill);
            EXPECT_EQ(rules.masteryCaps[skill], cap);
            EXPECT_EQ(rules.effectiveRankCaps[skill], 60);
            hero.setSkillValue(translated, CombinedSkillValue(63, MASTERY_NOVICE));
            EXPECT_EQ(hero.getActualSkillValue(translated), CombinedSkillValue(60, MASTERY_NOVICE));
            EXPECT_EQ(std::to_underlying(hero.maxSkillMastery(translated)), cap);
        }
        const std::array<unsigned, 7> additions = {0x0C00, 0x0C00, 0x0C00, 0x0CC0, 0x033F, 0x0300, 0x03C0};
        const std::array<unsigned, 7> sentinels = {0, 0, 0, 0, 0, 0x3002, 0x0002};
        const std::array<Attribute, 7> attributes = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER,
            ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY};
        unsigned immune = 0;
        for (int resistance = 0; resistance < 7; ++resistance) {
            const int bonus = additions[resistance] & (1u << cls) ? 5 : 0;
            const bool sentinel = sentinels[resistance] & (1u << cls);
            EXPECT_EQ(rules.resistanceAdditions[resistance], bonus);
            EXPECT_EQ(hero.GetBaseResistance(attributes[resistance]), sentinel ? 65000 : bonus);
            EXPECT_EQ(hero.GetActualResistance(attributes[resistance]), sentinel ? 65000 : bonus);
            if (sentinel)
                immune |= 1u << resistance;
        }
        EXPECT_EQ(rules.resistance65000Mask, immune);
        EXPECT_EQ(rules.highResistance, cls == 1 ? mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000 :
            mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS);
        EXPECT_EQ(rules.primaryAttack, cls >= 14 ? mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED :
            mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON);
        EXPECT_EQ(rules.spellAccess, mm8::ClassSpellAccessPolicy::CLASS_SPELL_ACCESS_NATIVE_LEARNED_STATE);
        const std::array<unsigned, 8> artifacts = {0x0300, 0x3000, 0x0C00, 0x0030, 0x000C, 0x0002, 0x0003, 0x0C00};
        for (size_t artifact = 0; artifact < artifacts.size(); ++artifact)
            EXPECT_EQ(rules.allowedRestrictedArtifacts[artifact], !!(artifacts[artifact] & (1u << cls)));
        EXPECT_EQ(form.promotions.size(), cls % 2 ? 0 : 1);
        if (cls % 2 == 0) {
            ASSERT_EQ(form.promotions.size(), 1);
            EXPECT_EQ(form.promotions.front().target, (mm8::ClassFormIdentity{cls + 1, std::nullopt}));
            EXPECT_EQ(form.promotions.front().vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
        }
        EXPECT_EQ(localization->className(hero), rules.name);
        EXPECT_EQ(localization->classDescription(hero), rules.description);
    }
}

GAME_TEST(MM8NativeClassDomains, AllSixteenFormsExposeExactNativeVitalsAtThreeLevelEndpoints) {
    // Class growth reaches the character sheet without healing or borrowing another family's mana stat.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    struct Row { int level; std::array<int, 16> health; std::array<int, 16> mana; };
    const std::array rows = {
        Row{1, {22, 23, 32, 33, 40, 43, 50, 53, 34, 36, 28, 29, 33, 34, 60, 60},
               {28, 30, 18, 20, 0, 0, 0, 0, 6, 7, 12, 14, 12, 14, 55, 60}},
        Row{10, {40, 50, 50, 60, 85, 115, 95, 125, 70, 90, 55, 65, 60, 70, 150, 150},
                {55, 75, 45, 65, 0, 0, 0, 0, 15, 25, 30, 50, 30, 50, 100, 150}},
        Row{200, {420, 620, 430, 630, 1035, 1635, 1045, 1645, 830, 1230, 625, 825, 630, 830, 2050, 2050},
                 {625, 1025, 615, 1015, 0, 0, 0, 0, 205, 405, 410, 810, 410, 810, 1050, 2050}}
    };
    auto &hero = pParty->pCharacters[0];
    for (int cls = 0; cls < 16; ++cls) {
        for (const auto &row : rows) {
            SCOPED_TRACE(fmt::format("class{} level{}", cls, row.level));
            neutralNativeBody(hero, cls);
            hero.uLevel = row.level;
            hero.health = 1;
            hero.mana = 0;
            game.goToInventory(0);
            game.pressGuiButton("CharacterWindow_Stats");
            auto vitals = tapes.custom([&] { return std::tuple{hero.GetMaxHealth(), hero.GetMaxMana(), hero.health, hero.mana}; });
            test.startTaping();
            game.tick();
            EXPECT_EQ(vitals, tape(std::tuple{row.health[cls], row.mana[cls], 1, 0}));
            test.stopTaping();
            game.goToGame();
        }
    }
}

GAME_TEST(MM8NativeClassDomains, EverySelectedMasteryCeilingAndTopicUsesItsNativePrerequisiteOrder) {
    // Native eligibility covers every class/topic, including promotion guidance and exact resource thresholds.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    const auto &catalog = *engine->_mm8SessionResources->view().classForms;
    const auto &rules = mm8::masteryTrainingRules();
    const auto &exe = mm8::executable();
    auto &hero = pParty->pCharacters[0];
    int acceptedTopics = 0;
    for (int event = 300; event <= 416; ++event) {
        const auto topic = mm8::decodeMasteryTrainingTopic(rules, event);
        if (!topic)
            continue;
        ++acceptedTopics;
        const int mastery = std::to_underlying(topic->mastery);
        for (int cls = 0; cls < 16; ++cls) {
            SCOPED_TRACE(fmt::format("class{} topic{}", cls, event));
            neutralNativeBody(hero, cls);
            const int cap = exe.u8(0x4FFD24 + cls * 39 + topic->nativeSkill);
            const int promotedCap = exe.u8(0x4FFD24 + (cls / 2 * 2 + 1) * 39 + topic->nativeSkill);
            mm8::MasteryTrainingStudent student{"native-domain-student", cls,
                CombinedSkillValue(rules.minimumRanks[mastery - 2], static_cast<Mastery>(mastery - 1)), 50, 50, 50,
                rules.fees[topic->nativeSkill][mastery - 2], true};
            const auto evaluate = [&] { return mm8::evaluateMasteryTraining(rules, *topic, student, catalog); };
            const auto expected = cap >= mastery ? mm8::MasteryTrainingStatus::TRAINING_ALLOWED :
                promotedCap >= mastery ? mm8::MasteryTrainingStatus::TRAINING_NEEDS_PROMOTION : mm8::MasteryTrainingStatus::TRAINING_UNAVAILABLE;
            EXPECT_EQ(evaluate().status, expected);
            EXPECT_EQ(std::to_underlying(hero.maxSkillMastery(topic->skill)), cap);
            if (cap < mastery) {
                student.canAct = false;
                student.learned = CombinedSkillValue::none();
                student.gold = 0;
                EXPECT_EQ(evaluate().status, expected);
                continue;
            }
            student.canAct = false;
            EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_CANNOT_ACT);
            student.canAct = true;
            const auto learned = student.learned;
            student.learned = CombinedSkillValue::none();
            EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_UNLEARNED);
            student.learned = CombinedSkillValue(learned.level(), topic->mastery);
            EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_ALREADY_MASTERED);
            student.learned = CombinedSkillValue(learned.level() - 1, learned.mastery());
            EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_REQUIREMENTS);
            student.learned = learned;
            if (student.gold > 0) {
                --student.gold;
                EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_POOR);
                ++student.gold;
            }
            EXPECT_EQ(evaluate().status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
        }
    }
    EXPECT_EQ(acceptedTopics, 105);
}

GAME_TEST(MM8NativeClassDomains, EveryNativeFormPaysForRepeatedLevelsAndRefusesPoorOrInsufficientExperience) {
    // Actual training input preserves gold, XP and skill points on poor and insufficient-XP refusals.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        neutralNativeBody(hero, cls);
        hero.uLevel = 1;
        hero.uSkillPoints = 0;
        hero.experience = 3000;
        hero.health = 1;
        hero.mana = 0;
        pParty->SetGold(10000);
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out06.odm", static_cast<HouseId>(93)));
        currentLocationInfo().reputation = 0;
        const int firstFee = cls % 2 ? 60 : 30;
        pParty->SetGold(firstFee - 1);
        auto level = charTapes.custom(0, [](const Character &body) { return body.uLevel; });
        auto points = charTapes.custom(0, [](const Character &body) { return body.uSkillPoints; });
        auto xp = charTapes.custom(0, [](const Character &body) { return body.experience; });
        auto gold = tapes.gold();
        test.startTaping();
        game.tick();
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick(2);
        EXPECT_EQ(level, tape(1));
        EXPECT_EQ(points, tape(0));
        EXPECT_EQ(xp, tape(3000));
        EXPECT_EQ(gold, tape(firstFee - 1));
        test.stopTaping();
        pParty->SetGold(firstFee);
        test.startTaping();
        game.tick();
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick(2);
        EXPECT_EQ(level, tape(1, 2));
        EXPECT_EQ(points, tape(0, 5));
        EXPECT_EQ(xp, tape(3000));
        EXPECT_EQ(gold, tape(firstFee - 1, firstFee, 0));
        EXPECT_EQ(hero.health, hero.GetMaxHealth());
        EXPECT_EQ(hero.mana, hero.GetMaxMana());
        test.stopTaping();
        pParty->SetGold(2 * firstFee);
        test.startTaping();
        game.tick();
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick(2);
        EXPECT_EQ(level, tape(1, 2, 3));
        EXPECT_EQ(points, tape(0, 5, 10));
        EXPECT_EQ(xp, tape(3000));
        EXPECT_EQ(gold, tape(firstFee - 1, firstFee, 0, 2 * firstFee, 0));
        test.stopTaping();
        pParty->SetGold(10000);
        test.startTaping();
        game.tick();
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick(2);
        EXPECT_EQ(level, tape(1, 2, 3));
        EXPECT_EQ(points, tape(0, 5, 10));
        EXPECT_EQ(xp, tape(3000));
        EXPECT_EQ(gold, tape(firstFee - 1, firstFee, 0, 2 * firstFee, 0, 10000));
        test.stopTaping();
        game.goToGame();
    }
}

GAME_TEST(MM8NativeClassDomains, PermanentTemporaryAndSkillTermsReachVitalsWithoutChangingCurrentResources) {
    // Permanent and temporary stats both affect vital maxima, but only permanent stats reach base-stat teacher prerequisites.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    const std::array<int, 16> statHealth = {46, 59, 56, 69, 100, 139, 110, 149, 82, 108, 64, 77, 69, 82, 180, 180};
    const std::array<int, 16> statMana = {64, 90, 54, 80, 0, 0, 0, 0, 18, 31, 36, 62, 36, 62, 115, 180};
    const std::array<int, 16> skillHealth = {52, 68, 62, 78, 115, 163, 125, 173, 94, 126, 73, 89, 78, 94, 210, 210};
    const std::array<int, 16> skillMana = {67, 95, 57, 85, 0, 0, 0, 0, 19, 33, 38, 66, 38, 66, 120, 190};
    auto &hero = pParty->pCharacters[0];
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        for (bool permanent : {false, true}) {
            neutralNativeBody(hero, cls);
            hero.uLevel = 10;
            hero.health = 1;
            hero.mana = 0;
            for (Attribute stat : {ATTRIBUTE_ENDURANCE, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY}) {
                if (permanent)
                    hero._stats[stat] = 20;
                else
                    hero._statBonuses[stat] = 7;
                EXPECT_EQ(hero.GetBaseStat(stat), permanent ? 20 : 13);
                EXPECT_EQ(hero.GetActualStat(stat), 20);
            }
            game.goToInventory(0);
            game.pressGuiButton("CharacterWindow_Stats");
            auto result = tapes.custom([&] { return std::tuple{hero.GetMaxHealth(), hero.GetMaxMana(), hero.health, hero.mana}; });
            test.startTaping();
            game.tick();
            EXPECT_EQ(result, tape(std::tuple{statHealth[cls], statMana[cls], 1, 0}));
            test.stopTaping();
            game.goToGame();
        }
        neutralNativeBody(hero, cls);
        hero.uLevel = 10;
        hero.health = 1;
        hero.mana = 0;
        hero.setSkillValue(SKILL_BODYBUILDING, CombinedSkillValue(3, MASTERY_EXPERT));
        hero.setSkillValue(SKILL_MEDITATION, CombinedSkillValue(2, MASTERY_EXPERT));
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Stats");
        auto result = tapes.custom([&] { return std::tuple{hero.GetMaxHealth(), hero.GetMaxMana(), hero.health, hero.mana}; });
        test.startTaping();
        game.tick();
        EXPECT_EQ(result, tape(std::tuple{skillHealth[cls], skillMana[cls], 1, 0}));
        test.stopTaping();
        game.goToGame();
    }
}

GAME_TEST(MM8NativeClassDomains, TrainingQuotesAndPaymentsUseNativeMerchantReputationAndMinimumFee) {
    // Training applies native Merchant/reputation rounding and the one-third fee floor before either refusal or payment.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    struct Row { Mastery mastery; std::array<int, 3> fees; };
    const std::array rows = {Row{MASTERY_NONE, {30, 60, 90}}, Row{MASTERY_NOVICE, {21, 51, 81}},
        Row{MASTERY_EXPERT, {20, 47, 77}}, Row{MASTERY_MASTER, {20, 43, 73}}, Row{MASTERY_GRANDMASTER, {20, 20, 20}}};
    constexpr std::array<int, 3> reputation = {-50, 0, 50};
    auto &hero = pParty->pCharacters[0];
    for (const auto &row : rows) {
        for (size_t rep = 0; rep < reputation.size(); ++rep) {
            SCOPED_TRACE(fmt::format("mastery{} reputation{}", std::to_underlying(row.mastery), reputation[rep]));
            neutralNativeBody(hero, 11);
            ASSERT_EQ(hero.maxSkillMastery(SKILL_MERCHANT), MASTERY_GRANDMASTER);
            hero.uLevel = 1;
            hero.experience = 1000;
            hero.uSkillPoints = 0;
            hero.health = 1;
            hero.mana = 0;
            if (row.mastery != MASTERY_NONE)
                hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue(7, row.mastery));
            pParty->SetGold(10000);
            ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out06.odm", static_cast<HouseId>(93)));
            currentLocationInfo().reputation = reputation[rep];
            ASSERT_EQ(pParty->GetPartyReputation(), reputation[rep]);
            game.tick();
            const auto option = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
            ASSERT_NE(option, pDialogueWindow->vButtons.end());
            EXPECT_EQ((*option)->label, localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, 2, row.fees[rep]));
            pParty->SetGold(row.fees[rep] - 1);
            auto gold = tapes.gold();
            auto level = charTapes.custom(0, [](const Character &body) { return body.uLevel; });
            auto points = charTapes.custom(0, [](const Character &body) { return body.uSkillPoints; });
            auto xp = charTapes.custom(0, [](const Character &body) { return body.experience; });
            test.startTaping();
            game.tick();
            game.pressGuiButton("HouseDialogue_Option0");
            game.tick(2);
            EXPECT_EQ(gold, tape(row.fees[rep] - 1));
            EXPECT_EQ(level, tape(1));
            EXPECT_EQ(points, tape(0));
            EXPECT_EQ(xp, tape(1000));
            test.stopTaping();
            pParty->SetGold(row.fees[rep]);
            test.startTaping();
            game.tick();
            game.pressGuiButton("HouseDialogue_Option0");
            game.tick(2);
            EXPECT_EQ(gold, tape(row.fees[rep] - 1, row.fees[rep], 0));
            EXPECT_EQ(level, tape(1, 2));
            EXPECT_EQ(points, tape(0, 5));
            EXPECT_EQ(xp, tape(1000));
            EXPECT_EQ(hero.health, hero.GetMaxHealth());
            EXPECT_EQ(hero.mana, hero.GetMaxMana());
            test.stopTaping();
            game.goToGame();
        }
    }
}
