#include "MM8MasteryTraining.h"

#include <cstdint>
#include <utility>

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"

#include "Utility/Exception.h"

namespace mm8 {

static int fee(const Executable &exe, uint32_t address) {
    const int value = exe.i32(address);
    if (value < 0)
        throw Exception("MM8 mastery fee at 0x{:X} is negative", address);
    return value;
}

MasteryTrainingRules decodeMasteryTrainingRules(const Executable &exe) {
    MasteryTrainingRules result;
    // Native0x4B301C dispatches through a byte table and a bounded36-entry code-address table.
    for (int index = 0; index < 117; ++index) {
        const int selector = exe.u8(0x4B3189 + index);
        if (selector >= 36)
            throw Exception("MM8 mastery topic has an invalid dispatch selector");
        const uint32_t target = exe.u32(0x4B30F9 + selector * 4);
        int skill;
        if (target == 0x4B30CD) {
            skill = -1;
        } else if (target == 0x4B30F5 && exe.u8(target) == 0x33 && exe.u8(target + 1) == 0xC0) {
            skill = 0;
        } else if (exe.u8(target) == 0x6A) {
            skill = exe.u8(target + 1);
        } else {
            throw Exception("MM8 mastery topic has an unsupported native dispatch body");
        }
        if (skill >= kSkillCount || skill < -1)
            throw Exception("MM8 mastery topic maps outside native skills");
        result.topicSkills[index] = skill;
    }
    for (int cls = 0; cls < kClassCount; ++cls)
        for (int skill = 0; skill < kSkillCount; ++skill) {
            const int cap = exe.u8(0x4FFD24 + cls * kSkillCount + skill);
            if (cap > 4)
                throw Exception("MM8 mastery class ceiling exceeds grandmaster");
            result.caps[cls][skill] = cap;
        }
    // Native0x4B3258..3294 establishes defaults before the skill-specific branches.
    const std::array<int, 3> defaults = {fee(exe, 0x4B3286), fee(exe, 0x4B3274), fee(exe, 0x4B325E)};
    for (int skill = 0; skill < kSkillCount; ++skill) {
        auto &cost = result.fees[skill];
        cost = defaults;
        if (skill >= 8 && skill <= 23)
            cost[0] = fee(exe, 0x4B3552);
        if (skill == 24 || (skill >= 26 && skill <= 31) || skill == 34 || skill == 37)
            cost[0] = fee(exe, 0x4B3540);
        if (skill >= 8 && skill <= 11)
            cost[1] = fee(exe, 0x4B34B7);
        if (skill >= 12 && skill <= 23)
            cost[1] = fee(exe, 0x4B34AD);
        if (skill == 24 || (skill >= 26 && skill <= 29) || skill == 31 || skill == 34 || skill == 37)
            cost[1] = fee(exe, skill == 27 ? 0x4B34C8 : 0x4B3504);
        if (skill >= 8 && skill <= 11)
            cost[2] = fee(exe, 0x4B33DF);
        if (skill == 24 || (skill >= 26 && skill <= 29) || skill == 31 || skill == 34 || skill == 36 || skill == 37)
            cost[2] = fee(exe, skill == 37 ? 0x4B343E : 0x4B344D);
        if (skill == 7)
            cost[2] = 0; // Explicit internal native Blaster branch; its topics take the error route.
    }
    result.minimumRanks = {exe.u8(0x4B350C), exe.u8(0x4B3460), exe.u8(0x4B339F)};
    result.minimumStat = exe.u8(0x4B34A3);
    for (int rank : result.minimumRanks)
        if (rank < 1 || rank > 63)
            throw Exception("MM8 mastery prerequisite exceeds native skill rank");
    return result;
}

const MasteryTrainingRules &masteryTrainingRules() {
    static const auto rules = decodeMasteryTrainingRules(executable());
    return rules;
}

std::optional<MasteryTrainingTopic> decodeMasteryTrainingTopic(const MasteryTrainingRules &rules, int eventId) {
    if (eventId < 300 || eventId > 416)
        return std::nullopt;
    const int native = rules.topicSkills[eventId - 300];
    const auto skill = engineSkill(native);
    if (!skill)
        return std::nullopt;
    return MasteryTrainingTopic{eventId, native, *skill, static_cast<Mastery>(2 + (eventId - 300) % 3)};
}

static void requireTrainingInputs(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                  const MasteryTrainingStudent &student) {
    const auto decoded = decodeMasteryTrainingTopic(rules, topic.eventId);
    if (!decoded || *decoded != topic || student.instanceId.empty() || student.nativeClass < 0 ||
        student.nativeClass >= kClassCount || student.gold < 0 || student.gold > UINT32_MAX || student.learned.level() > 63)
        throw Exception("MM8 mastery evaluation needs a matching topic, retained student and native state");
}

static MasteryTrainingEvaluation evaluateTrainingRequirements(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                                             const MasteryTrainingStudent &student, int cap,
                                                             const std::optional<ClassFormIdentity> &promotion) {
    const int mastery = std::to_underlying(topic.mastery);
    MasteryTrainingEvaluation result;
    result.fee = rules.fees[topic.nativeSkill][mastery - 2];
    if (result.fee < 0)
        throw Exception("MM8 mastery evaluation has a negative fee");
    if (cap < mastery) {
        if (promotion) {
            result.status = MasteryTrainingStatus::TRAINING_NEEDS_PROMOTION;
            result.promotionTarget = promotion;
            if (!promotion->form)
                result.promotedClass = promotion->nativeShadow;
        }
        return result;
    }
    if (!student.canAct)
        result.status = MasteryTrainingStatus::TRAINING_CANNOT_ACT;
    else if (!student.learned)
        result.status = MasteryTrainingStatus::TRAINING_UNLEARNED;
    else if (std::to_underlying(student.learned.mastery()) >= mastery)
        result.status = MasteryTrainingStatus::TRAINING_ALREADY_MASTERED;
    else if (student.learned.level() < rules.minimumRanks[mastery - 2] ||
             std::to_underlying(student.learned.mastery()) < mastery - 1 ||
             (mastery == 3 && ((topic.nativeSkill == 25 && student.personality < rules.minimumStat) ||
                               (topic.nativeSkill == 27 && student.endurance < rules.minimumStat) ||
                               (topic.nativeSkill == 38 && student.intelligence < rules.minimumStat))))
        result.status = MasteryTrainingStatus::TRAINING_REQUIREMENTS;
    else if (student.gold < result.fee)
        result.status = MasteryTrainingStatus::TRAINING_POOR;
    else
        result.status = MasteryTrainingStatus::TRAINING_ALLOWED;
    return result;
}

MasteryTrainingEvaluation evaluateMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                                 const MasteryTrainingStudent &student) {
    requireTrainingInputs(rules, topic, student);
    if (student.classForm)
        throw Exception("Native MM8 mastery training cannot discard a registered class form identity");
    const int mastery = std::to_underlying(topic.mastery);
    const int promoted = student.nativeClass / 2 * 2 + 1;
    std::optional<ClassFormIdentity> promotion;
    if (rules.caps[promoted][topic.nativeSkill] >= mastery)
        promotion = ClassFormIdentity{promoted, std::nullopt};
    return evaluateTrainingRequirements(rules, topic, student, rules.caps[student.nativeClass][topic.nativeSkill], promotion);
}

MasteryTrainingEvaluation evaluateMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                                 const MasteryTrainingStudent &student, const ClassFormCatalog &catalog) {
    requireTrainingInputs(rules, topic, student);
    const auto &form = catalog.resolve(student.nativeClass, student.classForm);
    const int mastery = std::to_underlying(topic.mastery);
    std::optional<ClassFormIdentity> promotion;
    if (form.rules.masteryCaps[topic.nativeSkill] < mastery) {
        for (const auto &edge : form.promotions) {
            const auto &target = catalog.resolve(edge.target.nativeShadow, edge.target.form);
            if (target.rules.masteryCaps[topic.nativeSkill] >= mastery) {
                promotion = target.identity;
                break;
            }
        }
    }
    return evaluateTrainingRequirements(rules, topic, student, form.rules.masteryCaps[topic.nativeSkill], promotion);
}

static MasteryTrainingChange trainingChange(const MasteryTrainingTopic &topic, const MasteryTrainingStudent &student,
                                           const MasteryTrainingEvaluation &result) {
    if (result.status != MasteryTrainingStatus::TRAINING_ALLOWED)
        throw Exception("MM8 mastery requirements changed before confirmation");
    std::optional<SpellId> spell;
    if (topic.nativeSkill >= 21 && topic.nativeSkill <= 23) {
        spell = engineSpell(100 + (topic.nativeSkill - 21) * 11 + std::to_underlying(topic.mastery) - 1);
        if (!spell)
            throw Exception("MM8 mastery racial spell has no supported owner");
    }
    return {topic.skill, CombinedSkillValue(student.learned.level(), topic.mastery), spell, result.fee};
}

MasteryTrainingChange prepareMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                           const MasteryTrainingStudent &student) {
    return trainingChange(topic, student, evaluateMasteryTraining(rules, topic, student));
}

MasteryTrainingChange prepareMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                           const MasteryTrainingStudent &student, const ClassFormCatalog &catalog,
                                           const ClassFormIdentity &expectedIdentity) {
    if (expectedIdentity != ClassFormIdentity{student.nativeClass, student.classForm})
        throw Exception("MM8 mastery student class form changed before confirmation");
    return trainingChange(topic, student, evaluateMasteryTraining(rules, topic, student, catalog));
}

} // namespace mm8
