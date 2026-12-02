#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Spells.h"

#include "Utility/Exception.h"

static constexpr uint32_t imageStart = 0x4B3000;

static void word(std::string *bytes, uint32_t address, uint32_t value, int width = 4) {
    for (int i = 0; i < width; ++i)
        bytes->at(address - imageStart + i) = static_cast<char>((value >> (8 * i)) & 255);
}

static std::string syntheticImage() {
    std::string bytes(0x500000 - imageStart, '\0');
    // Independent synthetic dispatch bodies, not a copy of native executable bytes or its tables.
    word(&bytes, 0x4B30F9, 0x4B30CD);
    word(&bytes, 0x4B30F5, 0xC033, 2);
    int selector = 1;
    for (int skill = 0; skill < 39; ++skill) {
        const bool absent = skill == 7 || skill == 32 || skill == 33 || skill == 36;
        for (int rank = 0; rank < 3; ++rank)
            word(&bytes, 0x4B3189 + skill * 3 + rank, absent ? 0 : selector, 1);
        if (absent)
            continue;
        const uint32_t target = skill == 0 ? 0x4B30F5 : 0x4B4000 + skill * 8;
        word(&bytes, 0x4B30F9 + selector++ * 4, target);
        if (skill) {
            word(&bytes, target, 0x6A, 1);
            word(&bytes, target + 1, skill, 1);
        }
    }
    for (int cls = 0; cls < 16; ++cls)
        for (int skill = 0; skill < 39; ++skill)
            word(&bytes, 0x4FFD24 + cls * 39 + skill, (cls + skill) % 5, 1);
    for (auto [address, value] : std::array<std::pair<uint32_t, int>, 12>{{
        {0x4B3286, 2000}, {0x4B3274, 5000}, {0x4B325E, 8000}, {0x4B3552, 1000}, {0x4B3540, 500},
        {0x4B34B7, 3000}, {0x4B34AD, 4000}, {0x4B34C8, 2500}, {0x4B3504, 2500}, {0x4B33DF, 7000},
        {0x4B343E, 6000}, {0x4B344D, 6000}}})
        word(&bytes, address, value);
    word(&bytes, 0x4B350C, 4, 1);
    word(&bytes, 0x4B3460, 7, 1);
    word(&bytes, 0x4B339F, 10, 1);
    word(&bytes, 0x4B34A3, 50, 1);
    return bytes;
}

static mm8::Executable executable(const std::string &bytes) {
    return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, imageStart, Blob::fromString(bytes), bytes.size()));
}

static mm8::MasteryTrainingRules rules() {
    return mm8::decodeMasteryTrainingRules(executable(syntheticImage()));
}

static mm8::MasteryTrainingStudent student() {
    return {"test:retained", 0, CombinedSkillValue(10, MASTERY_MASTER), 50, 50, 50, 10000, true};
}

UNIT_TEST(MM8MasteryTraining, NativeTopicShapeAndCopiedExecutableRules) {
    auto bytes = syntheticImage();
    word(&bytes, 0x4B3286, 2111);
    word(&bytes, 0x4B34AD, 4222);
    const auto copied = mm8::decodeMasteryTrainingRules(executable(bytes));
    EXPECT_EQ(copied.fees[0][0], 2111);
    EXPECT_EQ(copied.fees[12][1], 4222);
    EXPECT_EQ(copied.minimumRanks, (std::array<int, 3>{4, 7, 10}));
    EXPECT_EQ(copied.minimumStat, 50);
    for (int native = 0; native < 39; ++native) {
        for (int step = 0; step < 3; ++step) {
            const auto topic = mm8::decodeMasteryTrainingTopic(copied, 300 + native * 3 + step);
            if (native == 7 || native == 32 || native == 33 || native == 36) {
                EXPECT_FALSE(topic);
            } else {
                ASSERT_TRUE(topic);
                EXPECT_EQ(topic->nativeSkill, native);
                EXPECT_EQ(std::to_underlying(topic->mastery), step + 2);
            }
        }
    }
    EXPECT_FALSE(mm8::decodeMasteryTrainingTopic(copied, 299));
    EXPECT_FALSE(mm8::decodeMasteryTrainingTopic(copied, 417));
    EXPECT_EQ(mm8::decodeMasteryTrainingTopic(copied, 363)->skill, SKILL_DARK_ELF_ABILITY);
    EXPECT_EQ(mm8::decodeMasteryTrainingTopic(copied, 414)->skill, SKILL_LEARNING);
}

UNIT_TEST(MM8MasteryTraining, MalformedExecutableRefusesInsteadOfDispatching) {
    for (auto [address, value, width] : std::array<std::array<uint32_t, 3>, 5>{{
        {0x4B3189, 36, 1}, {0x4B30FD, 0xFFFFFFF0, 4}, {0x4FFD24 + 15 * 39 + 38, 5, 1},
        {0x4B3286, 0xFFFFFFFF, 4}, {0x4B339F, 64, 1}}}) {
        auto bytes = syntheticImage();
        word(&bytes, address, value, width);
        EXPECT_THROW((void) mm8::decodeMasteryTrainingRules(executable(bytes)), Exception);
    }
}

UNIT_TEST(MM8MasteryTraining, AllSixteenClassCeilingsAndTwoFormGuidance) {
    const auto copied = rules();
    for (int cls = 0; cls < 16; ++cls) {
        for (int native = 0; native < 39; ++native) {
            for (int mastery = 2; mastery <= 4; ++mastery) {
                const auto topic = mm8::decodeMasteryTrainingTopic(copied, 300 + native * 3 + mastery - 2);
                if (!topic)
                    continue;
                auto state = student();
                state.nativeClass = cls;
                state.learned = CombinedSkillValue(10, static_cast<Mastery>(mastery - 1));
                const auto result = mm8::evaluateMasteryTraining(copied, *topic, state);
                const int cap = (cls + native) % 5;
                if (cap >= mastery) {
                    EXPECT_EQ(result.status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
                } else if (((cls / 2 * 2 + 1) + native) % 5 >= mastery) {
                    EXPECT_EQ(result.status, mm8::MasteryTrainingStatus::TRAINING_NEEDS_PROMOTION);
                    EXPECT_EQ(result.promotedClass, cls / 2 * 2 + 1);
                } else {
                    EXPECT_EQ(result.status, mm8::MasteryTrainingStatus::TRAINING_UNAVAILABLE);
                }
            }
        }
    }
}

UNIT_TEST(MM8MasteryTraining, FeeFamiliesRetainDefaultsAndAllOverrides) {
    const auto copied = rules();
    EXPECT_EQ(copied.fees[0], (std::array<int, 3>{2000, 5000, 8000}));
    EXPECT_EQ(copied.fees[8], (std::array<int, 3>{1000, 3000, 7000}));
    EXPECT_EQ(copied.fees[12], (std::array<int, 3>{1000, 4000, 8000}));
    EXPECT_EQ(copied.fees[23], (std::array<int, 3>{1000, 4000, 8000}));
    for (int skill : {24, 26, 27, 28, 29, 31, 34, 37})
        EXPECT_EQ(copied.fees[skill], (std::array<int, 3>{500, 2500, 6000}));
    EXPECT_EQ(copied.fees[30], (std::array<int, 3>{500, 5000, 8000}));
    for (int skill : {25, 35, 38})
        EXPECT_EQ(copied.fees[skill], (std::array<int, 3>{2000, 5000, 8000}));
}

UNIT_TEST(MM8MasteryTraining, RankMasteryAndPermanentStatEndpoints) {
    auto copied = rules();
    for (auto &caps : copied.caps)
        caps.fill(4);
    for (int mastery = 2; mastery <= 4; ++mastery) {
        const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 300 + mastery - 2);
        auto state = student();
        state.learned = CombinedSkillValue(copied.minimumRanks[mastery - 2], static_cast<Mastery>(mastery - 1));
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
        state.learned = CombinedSkillValue(state.learned.level() - 1, state.learned.mastery());
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_REQUIREMENTS);
    }
    for (int native : {25, 27, 38}) {
        const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 301 + native * 3);
        auto state = student();
        state.learned = CombinedSkillValue(7, MASTERY_EXPERT);
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
        state.intelligence = state.personality = state.endurance = 49;
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_REQUIREMENTS);
    }
    // Light/Dark use the same native ceiling/rank policy, without MM7 quest/honorary class inputs.
    for (int native : {19, 20}) {
        auto state = student();
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, *mm8::decodeMasteryTrainingTopic(copied, 302 + native * 3), state).status,
            mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
    }
}

UNIT_TEST(MM8MasteryTraining, CompleteRefusalAndGoldBoundaries) {
    auto copied = rules();
    copied.caps[0].fill(4);
    const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 336);
    auto state = student();
    state.learned = CombinedSkillValue::novice(4);
    state.gold = copied.fees[12][0];
    EXPECT_EQ(mm8::prepareMasteryTraining(copied, topic, state).learned, CombinedSkillValue(4, MASTERY_EXPERT));
    --state.gold;
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_POOR);
    EXPECT_THROW((void) mm8::prepareMasteryTraining(copied, topic, state), Exception);
    EXPECT_EQ(state.learned, CombinedSkillValue::novice(4));
    state.gold = 10000;
    state.learned = {};
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_UNLEARNED);
    state.canAct = false;
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_CANNOT_ACT);
    state.canAct = true;
    state.learned = CombinedSkillValue(4, MASTERY_EXPERT);
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, state).status, mm8::MasteryTrainingStatus::TRAINING_ALREADY_MASTERED);
    state.nativeClass = 16;
    EXPECT_THROW((void) mm8::prepareMasteryTraining(copied, topic, state), Exception);
}

UNIT_TEST(MM8MasteryTraining, RacialChangesGrantExactlyThePurchasedSpellAndKeepRank) {
    auto copied = rules();
    copied.caps[0].fill(4);
    for (int school = 0; school < 3; ++school) {
        for (int mastery = 2; mastery <= 4; ++mastery) {
            const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 300 + (21 + school) * 3 + mastery - 2);
            auto state = student();
            state.learned = CombinedSkillValue(63, static_cast<Mastery>(mastery - 1));
            const auto change = mm8::prepareMasteryTraining(copied, topic, state);
            EXPECT_EQ(change.learned, CombinedSkillValue(63, static_cast<Mastery>(mastery)));
            ASSERT_TRUE(change.unlockedSpell);
            EXPECT_EQ(mm8::nativeSpellNumber(*change.unlockedSpell), 100 + 11 * school + mastery - 1);
            EXPECT_EQ(state.learned.mastery(), static_cast<Mastery>(mastery - 1));
        }
    }
}

UNIT_TEST(MM8MasteryTraining, OwnedExecutableUsesTheNativeDomains) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::Executable exe(data->read("mm8-rel.exe"));
    const auto copied = mm8::decodeMasteryTrainingRules(exe);
    EXPECT_EQ(copied.caps, mm8::decodeClassRules(exe).masteryCaps);
    EXPECT_EQ(copied.topicSkills, rules().topicSkills);
    EXPECT_EQ(copied.fees, rules().fees);
    EXPECT_EQ(copied.minimumRanks, rules().minimumRanks);
    EXPECT_EQ(copied.minimumStat, 50);
}

UNIT_TEST(MM8MasteryTraining, FeeAffordabilityAcceptsTheEntireUnsignedCarriedWord) {
    const auto copied = rules();
    const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 336);
    auto current = student();
    current.learned = CombinedSkillValue::novice(4);
    for (int64_t balance : {int64_t{INT32_MAX}, int64_t{0x80000000}, int64_t{UINT32_MAX}}) {
        current.gold = balance;
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current).status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
        EXPECT_EQ(mm8::prepareMasteryTraining(copied, topic, current).fee, copied.fees[12][0]);
        EXPECT_EQ(current.gold, balance);
    }
    current.gold = copied.fees[12][0] - 1;
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current).status, mm8::MasteryTrainingStatus::TRAINING_POOR);
    current.gold = int64_t{UINT32_MAX} + 1;
    EXPECT_THROW(mm8::evaluateMasteryTraining(copied, topic, current), Exception);
    current.gold = -1;
    EXPECT_THROW(mm8::evaluateMasteryTraining(copied, topic, current), Exception);
}

static mm8::ClassFormNativeContext trainingFormContext(const mm8::MasteryTrainingRules &training) {
    mm8::ClassFormNativeContext result;
    result.classes.masteryCaps = training.caps;
    result.effectiveRankCaps.fill(63);
    for (int cls = 0; cls < 16; ++cls) {
        result.names[cls] = "Synthetic native " + std::to_string(cls);
        for (auto &stat : result.classes.startingStats[cls])
            stat = {10, 25, 1, 1};
    }
    return result;
}

static mm8::ClassFormDefinition trainingForm(const mm8::ClassFormCatalog &native, std::string id, int shadow = 0) {
    mm8::ClassFormDefinition result;
    result.identity = {shadow, mm8::ClassFormRef{std::move(id), 3}};
    result.rules = native.resolve(shadow).rules;
    return result;
}

UNIT_TEST(MM8MasteryTraining, CatalogNativeParityCoversEveryClassAndDecodedTopic) {
    const auto copied = rules();
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, trainingFormContext(copied), {});
    for (int cls = 0; cls < 16; ++cls) {
        for (int event = 300; event <= 416; ++event) {
            const auto topic = mm8::decodeMasteryTrainingTopic(copied, event);
            if (!topic)
                continue;
            for (int condition = 0; condition < 6; ++condition) {
                auto current = student();
                current.nativeClass = cls;
                current.learned = CombinedSkillValue(10, static_cast<Mastery>(std::to_underlying(topic->mastery) - 1));
                if (condition == 1) current.canAct = false;
                if (condition == 2) current.learned = {};
                if (condition == 3) current.gold = 0;
                if (condition == 4) current.learned = CombinedSkillValue(1, MASTERY_NOVICE);
                if (condition == 5) current.learned = CombinedSkillValue(10, topic->mastery);
                const auto native = mm8::evaluateMasteryTraining(copied, *topic, current);
                const auto resolved = mm8::evaluateMasteryTraining(copied, *topic, current, catalog);
                EXPECT_EQ(resolved.status, native.status);
                EXPECT_EQ(resolved.fee, native.fee);
                EXPECT_EQ(resolved.promotedClass, native.promotedClass);
                if (native.promotedClass) {
                    ASSERT_TRUE(resolved.promotionTarget);
                    EXPECT_EQ(resolved.promotionTarget, (mm8::ClassFormIdentity{*native.promotedClass, std::nullopt}));
                } else {
                    EXPECT_FALSE(resolved.promotionTarget);
                }
                if (resolved.status == mm8::MasteryTrainingStatus::TRAINING_ALLOWED) {
                    const auto oldChange = mm8::prepareMasteryTraining(copied, *topic, current);
                    const auto newChange = mm8::prepareMasteryTraining(copied, *topic, current, catalog, {cls, std::nullopt});
                    EXPECT_EQ(newChange.skill, oldChange.skill);
                    EXPECT_EQ(newChange.learned, oldChange.learned);
                    EXPECT_EQ(newChange.unlockedSpell, oldChange.unlockedSpell);
                    EXPECT_EQ(newChange.fee, oldChange.fee);
                }
            }
        }
    }
}

UNIT_TEST(MM8MasteryTraining, SameShadowUsesOwnCapsWithoutNativeOrImplicitPromotionFallback) {
    const auto copied = rules();
    const auto context = trainingFormContext(copied);
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto enabled = trainingForm(native, "test:enabled");
    auto disabled = trainingForm(native, "test:disabled");
    enabled.rules.masteryCaps.fill(4);
    disabled.rules.masteryCaps.fill(1);
    const std::array definitions = {enabled, disabled};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 302);
    auto current = student();
    current.classForm = enabled.identity.form;
    const auto allowed = mm8::evaluateMasteryTraining(copied, topic, current, catalog);
    EXPECT_EQ(allowed.status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
    EXPECT_EQ(mm8::prepareMasteryTraining(copied, topic, current, catalog, enabled.identity).learned,
        CombinedSkillValue(10, MASTERY_GRANDMASTER));
    current.classForm = disabled.identity.form;
    const auto unavailable = mm8::evaluateMasteryTraining(copied, topic, current, catalog);
    EXPECT_EQ(unavailable.status, mm8::MasteryTrainingStatus::TRAINING_UNAVAILABLE);
    EXPECT_FALSE(unavailable.promotedClass);
    EXPECT_FALSE(unavailable.promotionTarget);
    EXPECT_THROW(mm8::prepareMasteryTraining(copied, topic, current, catalog, disabled.identity), Exception);
    EXPECT_EQ(current.learned, CombinedSkillValue(10, MASTERY_MASTER)); // Lower caps never erase retained learned state.
    EXPECT_THROW(mm8::evaluateMasteryTraining(copied, topic, current), Exception);
    EXPECT_THROW(mm8::prepareMasteryTraining(copied, topic, current), Exception);
}

UNIT_TEST(MM8MasteryTraining, PromotionGuidanceNamesTheFirstEligibleExplicitNativeOrRegisteredTarget) {
    auto copied = rules();
    copied.caps[5].fill(4);
    const auto context = trainingFormContext(copied);
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto initial = trainingForm(native, "test:initial");
    auto insufficient = trainingForm(native, "test:insufficient", 12);
    auto final = trainingForm(native, "test:final", 14);
    initial.rules.masteryCaps.fill(1);
    insufficient.rules.masteryCaps.fill(2);
    final.rules.masteryCaps.fill(4);
    initial.promotions = {{insufficient.identity}, {final.identity}, {{5, std::nullopt}}};
    const std::array definitions = {final, initial, insufficient};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    auto current = student();
    current.classForm = initial.identity.form;
    const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 302);
    const auto guidance = mm8::evaluateMasteryTraining(copied, topic, current, catalog);
    EXPECT_EQ(guidance.status, mm8::MasteryTrainingStatus::TRAINING_NEEDS_PROMOTION);
    EXPECT_EQ(guidance.promotionTarget, final.identity);
    EXPECT_FALSE(guidance.promotedClass); //14 is a wire shadow, not the name/identity of the custom target.
    initial.promotions = {{{5, std::nullopt}}, {final.identity}};
    const std::array reversed = {initial, insufficient, final};
    const mm8::ClassFormCatalog nativeFirst(GameTitle::MM8, context, reversed);
    const auto nativeGuidance = mm8::evaluateMasteryTraining(copied, topic, current, nativeFirst);
    EXPECT_EQ(nativeGuidance.promotionTarget, (mm8::ClassFormIdentity{5, std::nullopt}));
    EXPECT_EQ(nativeGuidance.promotedClass, 5);
    current.classForm = final.identity.form;
    current.nativeClass = 14;
    EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current, catalog).status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
}

UNIT_TEST(MM8MasteryTraining, CatalogPreparationRefusesMissingVersionShadowAndStaleQuotedIdentity) {
    const auto copied = rules();
    const auto context = trainingFormContext(copied);
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto good = trainingForm(native, "test:current");
    good.rules.masteryCaps.fill(4);
    const std::array definitions = {good};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 302);
    auto current = student();
    current.classForm = good.identity.form;
    const std::array<mm8::ClassFormIdentity, 4> stale = {{{0, std::nullopt},
        {1, good.identity.form}, {0, mm8::ClassFormRef{"test:current", 4}}, {0, mm8::ClassFormRef{"test:other", 3}}}};
    for (const auto &identity : stale) {
        EXPECT_THROW(mm8::prepareMasteryTraining(copied, topic, current, catalog, identity), Exception);
        EXPECT_EQ(current.learned, CombinedSkillValue(10, MASTERY_MASTER));
        EXPECT_EQ(current.gold, 10000);
    }
    for (int kind = 0; kind < 3; ++kind) {
        auto invalid = current;
        if (kind == 0) invalid.classForm->id = "test:missing";
        if (kind == 1) invalid.classForm->version = 4;
        if (kind == 2) invalid.nativeClass = 1;
        EXPECT_THROW(mm8::evaluateMasteryTraining(copied, topic, invalid, catalog), Exception);
        EXPECT_THROW(mm8::prepareMasteryTraining(copied, topic, invalid, catalog, {invalid.nativeClass, invalid.classForm}), Exception);
    }
    current.learned = CombinedSkillValue::novice(1);
    EXPECT_THROW(mm8::prepareMasteryTraining(copied, topic, current, catalog, good.identity), Exception);
    current.learned = CombinedSkillValue(10, MASTERY_MASTER);
    auto invalidTopic = topic;
    invalidTopic.nativeSkill = 38;
    EXPECT_THROW(mm8::evaluateMasteryTraining(copied, invalidTopic, current, catalog), Exception);
}

UNIT_TEST(MM8MasteryTraining, CatalogTrainingPreservesFeeStatRankAndLearnedRacialSpellPolicy) {
    const auto copied = rules();
    const auto context = trainingFormContext(copied);
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto custom = trainingForm(native, "test:scholar", 4);
    custom.rules.masteryCaps.fill(4);
    const std::array definitions = {custom};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    auto current = student();
    current.nativeClass = 4;
    current.classForm = custom.identity.form;
    for (int nativeSkill : {21, 22, 23}) {
        for (int mastery = 2; mastery <= 4; ++mastery) {
            const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 300 + nativeSkill * 3 + mastery - 2);
            current.learned = CombinedSkillValue(63, static_cast<Mastery>(mastery - 1));
            const auto change = mm8::prepareMasteryTraining(copied, topic, current, catalog, custom.identity);
            ASSERT_TRUE(change.unlockedSpell);
            EXPECT_EQ(mm8::nativeSpellNumber(*change.unlockedSpell), 100 + 11 * (nativeSkill - 21) + mastery - 1);
            EXPECT_EQ(change.learned, CombinedSkillValue(63, static_cast<Mastery>(mastery)));
            EXPECT_EQ(change.fee, copied.fees[nativeSkill][mastery - 2]);
            EXPECT_EQ(current.learned.mastery(), static_cast<Mastery>(mastery - 1));
        }
    }
    for (int nativeSkill : {25, 27, 38}) {
        const auto topic = *mm8::decodeMasteryTrainingTopic(copied, 301 + nativeSkill * 3);
        current.learned = CombinedSkillValue(7, MASTERY_EXPERT);
        current.intelligence = current.personality = current.endurance = 49;
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current, catalog).status, mm8::MasteryTrainingStatus::TRAINING_REQUIREMENTS);
        current.intelligence = current.personality = current.endurance = 50;
        current.gold = copied.fees[nativeSkill][1] - 1;
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current, catalog).status, mm8::MasteryTrainingStatus::TRAINING_POOR);
        ++current.gold;
        EXPECT_EQ(mm8::evaluateMasteryTraining(copied, topic, current, catalog).status, mm8::MasteryTrainingStatus::TRAINING_ALLOWED);
        current.gold = 10000;
    }
}
