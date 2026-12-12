#include "MM8ArtifactEffects.h"

#include <utility>

namespace mm8 {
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
