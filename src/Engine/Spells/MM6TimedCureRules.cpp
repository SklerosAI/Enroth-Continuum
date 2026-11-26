#include "Engine/Spells/MM6TimedCureRules.h"

#include <array>
#include <span>
#include <stdexcept>
#include <utility>

#include "Engine/MM6/MM6ArtifactBonus.h"

namespace mm6 {

static constexpr std::array<int, 11> kSpellIds = {23, 40, 49, 53, 55, 57, 60, 64, 67, 72, 74};

static constexpr std::array kSleep = {CONDITION_SLEEP};
static constexpr std::array kPetrified = {CONDITION_PETRIFIED};
static constexpr std::array kCursed = {CONDITION_CURSED};
static constexpr std::array kDead = {CONDITION_DEAD};
static constexpr std::array kEradicated = {CONDITION_ERADICATED};
static constexpr std::array kFear = {CONDITION_FEAR};
static constexpr std::array kParalyzed = {CONDITION_PARALYZED};
static constexpr std::array kInsane = {CONDITION_INSANE};
static constexpr std::array kWeak = {CONDITION_WEAK};
static constexpr std::array kPoison = {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE};
static constexpr std::array kDisease = {CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE};

static std::span<const Condition> conditionsForSpell(SpellId spellId) {
    switch (std::to_underlying(spellId)) {
        case 23: return kSleep;
        case 40: return kPetrified;
        case 49: return kCursed;
        case 53: return kDead;
        case 55: return kEradicated;
        case 57: return kFear;
        case 60: return kParalyzed;
        case 64: return kInsane;
        case 67: return kWeak;
        case 72: return kPoison;
        case 74: return kDisease;
        default: throw std::runtime_error("Unsupported MM6 timed cure spell ID");
    }
}

static int secondsPerSkill(SpellId spellId, Mastery mastery, TimedCureWindow window) {
    // MM6.exe cases 0x424EBC (23), 0x426355 (40), 0x426B01 (49), 0x427009 (53), 0x427275 (55), 0x427534 (57),
    // 0x427741 (60), 0x4279FC (64), 0x427D8C (67), 0x42800D (72) and 0x428288 (74).
    const int id = std::to_underlying(spellId);
    const bool tripled = window == TIMED_CURE_WINDOW_ORIGINAL && id != 40 && id != 49 && id != 53;
    switch (mastery) {
        case MASTERY_NOVICE: return 180;
        case MASTERY_EXPERT: return tripled ? 10800 : 3600;
        case MASTERY_MASTER: return tripled ? 259200 : 86400;
        default: throw std::runtime_error("MM6 timed cure has invalid mastery");
    }
}

bool isTimedCureSpell(SpellId spellId) {
    for (int id : kSpellIds)
        if (std::to_underlying(spellId) == id)
            return true;
    return false;
}

Condition timedCureCondition(SpellId spellId) {
    return conditionsForSpell(spellId).front();
}

bool applyTimedCure(SpellId spellId, Mastery mastery, int skillLevel, Time now, CharacterConditions &conditions,
                    TimedCureWindow window) {
    const std::span<const Condition> cured = conditionsForSpell(spellId);
    const int rank = std::to_underlying(mastery);
    if (rank < 1 || rank > 3 || skillLevel < 1 || skillLevel > kMaxCastSkillLevel || !now.isValid())
        throw std::runtime_error("MM6 timed cure has invalid mastery, skill or time");
    for (Condition condition : cured)
        if (conditions.has(condition) && conditions.get(condition) > now)
            throw std::runtime_error("MM6 timed cure condition starts in the future");
    const Duration limit = Duration::fromSeconds(secondsPerSkill(spellId, mastery, window) * skillLevel);
    bool result = false;
    for (Condition condition : cured) {
        if (!conditions.has(condition) || now - conditions.get(condition) >= limit)
            continue;
        conditions.reset(condition);
        result = true;
    }
    return result;
}

}  // namespace mm6
