#include "MM8ConditionRules.h"

#include <utility>

namespace mm8 {
bool isPoisonCondition(Condition condition) {
    return condition == CONDITION_POISON_WEAK || condition == CONDITION_POISON_MEDIUM || condition == CONDITION_POISON_SEVERE;
}

bool artifactProtectsCondition(ItemId item, Condition condition) {
    const int id = std::to_underlying(item);
    switch (condition) {
    case CONDITION_SLEEP: return id == 518 || id == 534;
    case CONDITION_FEAR: return id == 534 || id == 537;
    case CONDITION_POISON_WEAK: case CONDITION_POISON_MEDIUM: case CONDITION_POISON_SEVERE:
    case CONDITION_DISEASE_WEAK: case CONDITION_DISEASE_MEDIUM: case CONDITION_DISEASE_SEVERE: return id == 511;
    case CONDITION_PARALYZED: return id == 511 || id == 534;
    case CONDITION_PETRIFIED: return id == 534;
    default: return false;
    }
}
} // namespace mm8
