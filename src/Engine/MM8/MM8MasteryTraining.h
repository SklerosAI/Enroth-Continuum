#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm8 {

class Executable;

/** Copied GOG topic dispatch, class ceilings and instruction-derived fees and thresholds. No live state. */
struct MasteryTrainingRules {
    std::array<int, 117> topicSkills = {}; // Topics300..416; -1 is the native error route.
    std::array<std::array<int, kSkillCount>, kClassCount> caps = {};
    std::array<std::array<int, 3>, kSkillCount> fees = {};
    std::array<int, 3> minimumRanks = {};
    int minimumStat = 0;
    bool operator==(const MasteryTrainingRules &) const = default;
};

struct MasteryTrainingTopic {
    int eventId = 0;
    int nativeSkill = 0;
    Skill skill = SKILL_INVALID;
    Mastery mastery = MASTERY_NONE;
    bool operator==(const MasteryTrainingTopic &) const = default;
};

/** Permanent base-stat getters include permanent item bonuses, but exclude temporary attribute buffs. */
struct MasteryTrainingStudent {
    std::string instanceId;
    int nativeClass = -1;
    CombinedSkillValue learned;
    int intelligence = 0;
    int personality = 0;
    int endurance = 0;
    int64_t gold = 0; // Full native unsigned32 carried balance, not a debug display override.
    bool canAct = false;
    std::optional<ClassFormRef> classForm = std::nullopt; // Explicit identity; the native-only API refuses it.
};

enum class MasteryTrainingStatus {
    TRAINING_ALLOWED,
    TRAINING_UNAVAILABLE,
    TRAINING_NEEDS_PROMOTION,
    TRAINING_CANNOT_ACT,
    TRAINING_UNLEARNED,
    TRAINING_ALREADY_MASTERED,
    TRAINING_REQUIREMENTS,
    TRAINING_POOR,
};

struct MasteryTrainingEvaluation {
    MasteryTrainingStatus status = MasteryTrainingStatus::TRAINING_UNAVAILABLE;
    int fee = 0;
    std::optional<int> promotedClass; // Compatibility for native promotion targets only, never a custom shadow.
    std::optional<ClassFormIdentity> promotionTarget;
};

struct MasteryTrainingChange {
    Skill skill;
    CombinedSkillValue learned;
    std::optional<SpellId> unlockedSpell;
    int fee;
};

MasteryTrainingRules decodeMasteryTrainingRules(const Executable &exe);
const MasteryTrainingRules &masteryTrainingRules();
std::optional<MasteryTrainingTopic> decodeMasteryTrainingTopic(const MasteryTrainingRules &rules, int eventId);
MasteryTrainingEvaluation evaluateMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                                 const MasteryTrainingStudent &student);
/** Catalog rules are authoritative; the first eligible direct explicit promotion edge supplies guidance. */
MasteryTrainingEvaluation evaluateMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                                 const MasteryTrainingStudent &student, const ClassFormCatalog &catalog);
/** Returns the entire checked change before publication. Does not change the input, draw RNG or advance time. */
MasteryTrainingChange prepareMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                           const MasteryTrainingStudent &student);

/** Revalidates the copied quoted identity; callers must still publish against the same live student. No state is erased. */
MasteryTrainingChange prepareMasteryTraining(const MasteryTrainingRules &rules, const MasteryTrainingTopic &topic,
                                           const MasteryTrainingStudent &student, const ClassFormCatalog &catalog,
                                           const ClassFormIdentity &expectedIdentity);

} // namespace mm8
