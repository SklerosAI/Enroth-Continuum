#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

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
