#pragma once

#include <string>

#include "Engine/MM8/MM8ClassForms.h"

inline mm8::ClassFormNativeContext enhancedMinotaurTestContext() {
    mm8::ClassFormNativeContext result;
    result.effectiveRankCaps.fill(60);
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        result.names[cls] = "Synthetic native " + std::to_string(cls);
        result.descriptions[cls] = "Synthetic native description";
        result.classes.hpBase[cls] = 10 + cls;
        result.classes.hpPerLevel[cls] = 1 + cls;
        result.classes.spBase[cls] = 20 + cls;
        result.classes.spPerLevel[cls] = 2 + cls;
        result.classes.manaAttribute[cls] = mm8::ManaAttribute::None;
        result.classes.masteryCaps[cls].fill(2);
        for (auto &stat : result.classes.startingStats[cls])
            stat = {10, 30, 1, 1};
    }
    result.classes.manaAttribute[2] = mm8::ManaAttribute::Personality;
    result.classes.manaAttribute[3] = mm8::ManaAttribute::Personality;
    result.classes.masteryCaps[2][28] = 3;
    result.classes.masteryCaps[3][28] = 4;
    result.classes.startingSkills[4][3] = 2; // Synthetic given Axe and Leather, optional Sword and Bow.
    result.classes.startingSkills[4][9] = 2;
    result.classes.startingSkills[4][1] = 1;
    result.classes.startingSkills[4][5] = 1;
    for (int i = 0; i < mm8::kConditionCount; ++i)
        result.combat.conditionOrder[i] = i;
    result.combat.ageThresholds = {50, 100, 150, 65535};
    return result;
}
