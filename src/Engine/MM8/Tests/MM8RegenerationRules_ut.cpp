#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8RegenerationRules.h"

UNIT_TEST(MM8RegenerationRules, NativeArtifactIdentitiesAndOrdinaryEnchantCutoffAreSeparate) {
    for (int id = 0; id <= 802; ++id) {
        EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(id), ITEM_ENCHANTMENT_NULL),
            (mm8::EquipmentRegeneration{id == 509 || id == 520, id == 513})) << id;
    }
    for (auto enchantment : {ITEM_ENCHANTMENT_OF_REGENERATION, ITEM_ENCHANTMENT_OF_LIFE,
            ITEM_ENCHANTMENT_OF_PHOENIX, ITEM_ENCHANTMENT_OF_TROLL})
        EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(151), enchantment), (mm8::EquipmentRegeneration{true, false}));
    for (auto enchantment : {ITEM_ENCHANTMENT_OF_MANA, ITEM_ENCHANTMENT_OF_ECLIPSE, ITEM_ENCHANTMENT_OF_UNICORN})
        EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(151), enchantment), (mm8::EquipmentRegeneration{false, true}));
    EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(1), ITEM_ENCHANTMENT_OF_PLENTY), (mm8::EquipmentRegeneration{true, true}));
    EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(152), ITEM_ENCHANTMENT_OF_PLENTY), mm8::EquipmentRegeneration());
    EXPECT_EQ(mm8::equipmentRegeneration(ITEM_NULL, ITEM_ENCHANTMENT_OF_PLENTY), mm8::EquipmentRegeneration());
    // MM7 Ethric515, Hermes529, Mind'sEye532 and Hero'sBelt535 confer no periodic MM8 effect.
    for (int id : {515, 529, 532, 535})
        EXPECT_EQ(mm8::equipmentRegeneration(static_cast<ItemId>(id), ITEM_ENCHANTMENT_OF_PLENTY), mm8::EquipmentRegeneration());
}

UNIT_TEST(MM8RegenerationRules, SkillHealingDependsOnLearnedMasteryNotRank) {
    for (int rank : {1, 7, 60, 63})
        for (auto mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            EXPECT_EQ(mm8::regenerationSkillHealing(rank, mastery), static_cast<int>(mastery));
    EXPECT_EQ(mm8::regenerationSkillHealing(0, MASTERY_NONE), 0);
    EXPECT_EQ(mm8::regenerationSkillHealing(0, MASTERY_GRANDMASTER), 0);
    EXPECT_EQ(mm8::regenerationSkillHealing(1, MASTERY_NONE), 0);
}
