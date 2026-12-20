#include "MM8ArtifactEffects.h"

#include <utility>

namespace mm8 {
// Bow44 leaves are GOG490343/4903C0/4904E9. Their live caller retains its learned-skill gate.
ArtifactAttributeRule artifactAttributeRule(ItemId id, Attribute attribute) {
    switch (std::to_underlying(id)) {
    case 500:
        if (attribute == ATTRIBUTE_ACCURACY)
            return {40};
        break;
    case 501:
        if (attribute == ATTRIBUTE_MIGHT)
            return {40};
        break;
    case 502:
        if (attribute == ATTRIBUTE_RESIST_AIR)
            return {30};
        if (attribute == ATTRIBUTE_SKILL_ARMSMASTER)
            return {0, 7};
        break;
    case 503:
        if (attribute == ATTRIBUTE_ENDURANCE || attribute == ATTRIBUTE_LUCK)
            return {40};
        break;
    case 504:
        if (attribute == ATTRIBUTE_MIGHT)
            return {20};
        break;
    case 505:
        if (attribute == ATTRIBUTE_RESIST_FIRE)
            return {40};
        break;
    case 506:
        if (attribute == ATTRIBUTE_ENDURANCE)
            return {20};
        break;
    case 507:
        if (attribute == ATTRIBUTE_MIGHT ||
            attribute == ATTRIBUTE_INTELLIGENCE ||
            attribute == ATTRIBUTE_PERSONALITY ||
            attribute == ATTRIBUTE_ENDURANCE ||
            attribute == ATTRIBUTE_ACCURACY ||
            attribute == ATTRIBUTE_SPEED ||
            attribute == ATTRIBUTE_LUCK)
            return {10};
        break;
    case 509:
        if (attribute == ATTRIBUTE_PERSONALITY)
            return {40};
        break;
    case 510:
        if (attribute == ATTRIBUTE_MIGHT || attribute == ATTRIBUTE_ENDURANCE)
            return {20};
        break;
    case 512:
        if (attribute == ATTRIBUTE_ACCURACY)
            return {50};
        if (attribute == ATTRIBUTE_SKILL_BOW)
            return {4};
        break;
    case 513:
        if (attribute == ATTRIBUTE_ENDURANCE)
            return {30};
        break;
    case 514:
        if (attribute == ATTRIBUTE_MIGHT ||
            attribute == ATTRIBUTE_INTELLIGENCE ||
            attribute == ATTRIBUTE_PERSONALITY ||
            attribute == ATTRIBUTE_ENDURANCE ||
            attribute == ATTRIBUTE_ACCURACY ||
            attribute == ATTRIBUTE_SPEED ||
            attribute == ATTRIBUTE_LUCK ||
            attribute == ATTRIBUTE_RESIST_FIRE ||
            attribute == ATTRIBUTE_RESIST_AIR ||
            attribute == ATTRIBUTE_RESIST_WATER ||
            attribute == ATTRIBUTE_RESIST_EARTH ||
            attribute == ATTRIBUTE_RESIST_MIND ||
            attribute == ATTRIBUTE_RESIST_BODY)
            return {10};
        break;
    case 515:
        if (attribute == ATTRIBUTE_ACCURACY || attribute == ATTRIBUTE_SPEED)
            return {15};
        break;
    case 516:
        if (attribute == ATTRIBUTE_SKILL_SPIRIT)
            return {0, 0, SKILL_SPIRIT};
        if (attribute == ATTRIBUTE_SKILL_MIND)
            return {0, 0, SKILL_MIND};
        if (attribute == ATTRIBUTE_SKILL_BODY)
            return {0, 0, SKILL_BODY};
        break;
    case 517:
        if (attribute == ATTRIBUTE_SKILL_TRAP_DISARM ||
            attribute == ATTRIBUTE_SKILL_ARMSMASTER ||
            attribute == ATTRIBUTE_SKILL_BOW)
            return {8};
        break;
    case 518:
        if (attribute == ATTRIBUTE_SPEED)
            return {30};
        break;
    case 519:
        if (attribute == ATTRIBUTE_RESIST_FIRE ||
            attribute == ATTRIBUTE_RESIST_AIR ||
            attribute == ATTRIBUTE_RESIST_WATER ||
            attribute == ATTRIBUTE_RESIST_EARTH)
            return {40};
        break;
    case 520:
        if (attribute == ATTRIBUTE_INTELLIGENCE || attribute == ATTRIBUTE_PERSONALITY)
            return {15};
        break;
    case 521:
        if (attribute == ATTRIBUTE_INTELLIGENCE)
            return {50};
        if (attribute == ATTRIBUTE_SKILL_DARK)
            return {0, 0, SKILL_DARK};
        break;
    case 522:
        if (attribute == ATTRIBUTE_INTELLIGENCE)
            return {30};
        if (attribute == ATTRIBUTE_RESIST_FIRE ||
            attribute == ATTRIBUTE_RESIST_AIR ||
            attribute == ATTRIBUTE_RESIST_WATER ||
            attribute == ATTRIBUTE_RESIST_EARTH ||
            attribute == ATTRIBUTE_RESIST_MIND ||
            attribute == ATTRIBUTE_RESIST_BODY)
            return {10};
        break;
    case 523:
        if (attribute == ATTRIBUTE_PERSONALITY)
            return {-15};
        if (attribute == ATTRIBUTE_RESIST_WATER)
            return {-50};
        break;
    case 524:
        if (attribute == ATTRIBUTE_ACCURACY || attribute == ATTRIBUTE_SPEED)
            return {70};
        if (attribute == ATTRIBUTE_AC_BONUS)
            return {-20};
        break;
    case 525:
        if (attribute == ATTRIBUTE_SPEED)
            return {-20};
        break;
    case 526:
        if (attribute == ATTRIBUTE_MIGHT || attribute == ATTRIBUTE_ACCURACY)
            return {70};
        if (attribute == ATTRIBUTE_INTELLIGENCE || attribute == ATTRIBUTE_PERSONALITY)
            return {-50};
        break;
    case 527:
        if (attribute == ATTRIBUTE_MIGHT)
            return {50};
        if (attribute == ATTRIBUTE_LUCK)
            return {-40};
        break;
    case 528:
        if (attribute == ATTRIBUTE_RESIST_FIRE)
            return {-70};
        if (attribute == ATTRIBUTE_RESIST_WATER)
            return {70};
        break;
    case 529:
        if (attribute == ATTRIBUTE_MIGHT)
            return {40};
        if (attribute == ATTRIBUTE_ACCURACY)
            return {-40};
        break;
    case 530:
        if (attribute == ATTRIBUTE_AC_BONUS)
            return {-40};
        if (attribute == ATTRIBUTE_SKILL_FIRE)
            return {0, 0, SKILL_FIRE};
        if (attribute == ATTRIBUTE_SKILL_AIR)
            return {0, 0, SKILL_AIR};
        if (attribute == ATTRIBUTE_SKILL_WATER)
            return {0, 0, SKILL_WATER};
        if (attribute == ATTRIBUTE_SKILL_EARTH)
            return {0, 0, SKILL_EARTH};
        break;
    case 531:
        if (attribute == ATTRIBUTE_ACCURACY)
            return {100};
        if (attribute == ATTRIBUTE_AC_BONUS)
            return {-20};
        if (attribute == ATTRIBUTE_SKILL_BOW)
            return {5};
        break;
    case 532:
        if (attribute == ATTRIBUTE_ACCURACY)
            return {-50};
        break;
    case 533:
        if (attribute == ATTRIBUTE_INTELLIGENCE)
            return {70};
        if (attribute == ATTRIBUTE_PERSONALITY)
            return {80};
        if (attribute == ATTRIBUTE_RESIST_MIND || attribute == ATTRIBUTE_RESIST_SPIRIT)
            return {-30};
        break;
    case 534:
        if (attribute == ATTRIBUTE_PERSONALITY || attribute == ATTRIBUTE_LUCK)
            return {-15};
        break;
    case 535:
        if (attribute == ATTRIBUTE_INTELLIGENCE)
            return {40};
        if (attribute == ATTRIBUTE_ENDURANCE)
            return {-20};
        if (attribute == ATTRIBUTE_SKILL_ALCHEMY)
            return {5};
        if (attribute == ATTRIBUTE_SKILL_WATER)
            return {0, 0, SKILL_WATER};
        break;
    case 536:
        if (attribute == ATTRIBUTE_PERSONALITY)
            return {-50};
        if (attribute == ATTRIBUTE_LUCK)
            return {90};
        break;
    case 537:
        if (attribute == ATTRIBUTE_MIGHT)
            return {100};
        if (attribute == ATTRIBUTE_ACCURACY)
            return {-30};
        if (attribute == ATTRIBUTE_AC_BONUS)
            return {-15};
        break;
    default: break;
    }
    return {};
}

std::optional<ArtifactDamageRule> artifactDamageRule(ItemId id, bool fixedRanges, bool fixedElderaxe) {
    const int extra = fixedRanges ? 1 : 0;
    switch (std::to_underlying(id)) {
    case 500: return ArtifactDamageRule{DAMAGE_LIGHT, 10, 10 + extra};
    case 501: return ArtifactDamageRule{DAMAGE_DARK, 10, 10 + extra};
    case 504: return ArtifactDamageRule{fixedElderaxe ? DAMAGE_WATER : DAMAGE_FIRE, 6, 6 + extra};
    case 505: case 525: return ArtifactDamageRule{DAMAGE_FIRE, 10, 10 + extra};
    case 507: case 510: return ArtifactDamageRule{DAMAGE_BODY, 10, 10 + extra};
    case 508: return ArtifactDamageRule{DAMAGE_BODY, 10, 0, true};
    case 527: return ArtifactDamageRule{DAMAGE_FIRE, 0, 0, true};
    case 529: return ArtifactDamageRule{DAMAGE_AIR, 4, 6 + extra};
    default: return std::nullopt; // Preserve the generic enchantment consumer for unmatched items.
    }
}

bool weaponHasNativeSwift(ItemId id) {
    switch (std::to_underlying(id)) {
    case 504: case 506: case 512: case 515: case 518: case 532: return true;
    default: return false;
    }
}
} // namespace mm8
