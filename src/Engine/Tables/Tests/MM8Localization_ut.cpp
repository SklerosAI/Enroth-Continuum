#include <array>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"

#include "Utility/Memory/Blob.h"
#include "Utility/Segment.h"
#include "Utility/String/Transformations.h"

static std::unique_ptr<Localization> loadMm8Localization(const MM8TestData &data) {
    Blob global = data.textData("global.txt");
    Blob classes = data.textData("class.txt");
    Blob skills = data.textData("skilldes.txt");
    Blob stats = data.textData("stats.txt");
    auto result = std::make_unique<Localization>();
    result->initialize(GameTitle::MM8, global.str(), classes.str(), skills.str(), stats.str());
    return result;
}

UNIT_TEST(MM8Localization, ClassNames) {
    // MM8's global.txt numbers strings past MM7's ids, so the loader wrote out of bounds and MM8 classes had no names.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<Localization> localization;
    ASSERT_NO_THROW(localization = loadMm8Localization(*data));

    EXPECT_EQ(localization->className(CLASS_MM8_NECROMANCER), "Necromancer");
    EXPECT_EQ(localization->className(CLASS_MM8_PRIEST_OF_LIGHT), "Priest of the Sun"); // class.txt says "Priest of Light", the game doesn't read it.
    EXPECT_EQ(localization->className(CLASS_MM8_NOSFERATU), "Nosferatu");
    EXPECT_EQ(localization->className(CLASS_MM8_DRAGON), "Dragon");
    EXPECT_EQ(localization->className(CLASS_MM8_GREAT_WYRM), "Great Wyrm");
    EXPECT_EQ(localization->str(LSTR_FMT_S_STOLE_D_ITEM), "%s stole %s!");

    EXPECT_FALSE(localization->classDescription(CLASS_MM8_DRAGON).empty());
    EXPECT_FALSE(localization->classDescription(CLASS_MM8_GREAT_WYRM).empty());
    EXPECT_NE(localization->classDescription(CLASS_MM8_DRAGON), localization->classDescription(CLASS_MM8_GREAT_WYRM));
}

UNIT_TEST(MM8Localization, RedefinedIdsDontNameClasses) {
    // MM8's global.txt reuses MM7's Ranger and Ranger Lord ids for other lines, and those lines showed up as class names.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<Localization> localization;
    ASSERT_NO_THROW(localization = loadMm8Localization(*data));

    ASSERT_FALSE(localization->str(LSTR_RANGER).empty());
    ASSERT_NE(localization->str(LSTR_RANGER), "Ranger");
    ASSERT_NE(localization->str(LSTR_RANGER_LORD), "Ranger Lord");
    for (Class classType : Segment(CLASS_FIRST, CLASS_LAST_MM8)) {
        EXPECT_NE(localization->className(classType), localization->str(LSTR_RANGER)) << std::to_underlying(classType);
        EXPECT_NE(localization->className(classType), localization->str(LSTR_RANGER_LORD)) << std::to_underlying(classType);
    }
}

UNIT_TEST(MM8Localization, SkillNames) {
    // MM8's skilldes.txt lists skills in MM8's order, so MM7's order gave Repair the Dragon Ability description.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<Localization> localization;
    ASSERT_NO_THROW(localization = loadMm8Localization(*data));

    EXPECT_EQ(localization->skillName(SKILL_REPAIR), "Repair Item");
    EXPECT_EQ(localization->skillName(SKILL_ITEM_ID), "ID Item");
    EXPECT_EQ(localization->skillName(SKILL_REGENERATION), "Regeneration");
    EXPECT_EQ(localization->skillName(SKILL_DARK_ELF_ABILITY), "Dark Elf Ability");
    EXPECT_EQ(localization->skillName(SKILL_VAMPIRE_ABILITY), "Vampire Ability"); // Also the Vampire spell school's name.
    EXPECT_EQ(localization->skillName(SKILL_DRAGON_ABILITY), "Dragon Ability");
    EXPECT_EQ(localization->skillName(SKILL_DIPLOMACY), "");
    EXPECT_EQ(localization->skillName(SKILL_INVALID), "None");
    EXPECT_EQ(localization->spellSchoolName(MAGIC_SCHOOL_DARK), "Dark");

    EXPECT_TRUE(localization->skillDescriptionNormal(SKILL_REPAIR).starts_with("Ability to repair"));
    EXPECT_TRUE(localization->skillDescriptionNormal(SKILL_DRAGON_ABILITY).starts_with("Can cast Fear"));
    EXPECT_FALSE(localization->skillDescription(SKILL_REGENERATION).empty());
    EXPECT_FALSE(localization->skillDescriptionGrand(SKILL_LEARNING).empty());
    EXPECT_EQ(localization->skillDescription(SKILL_THIEVERY), "");
}

UNIT_TEST(MM8Localization, GlobalIdsPastMM7) {
    // MM8's global.txt runs past MM7's last id, and the loader dropped every string there, Reanimate's message 750 among
    // them.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<Localization> localization;
    ASSERT_NO_THROW(localization = loadMm8Localization(*data));

    EXPECT_EQ(localization->str(static_cast<LstrId>(677)), "Necromancer");
    EXPECT_EQ(localization->str(static_cast<LstrId>(693)), "Dark Elf Ability");
    EXPECT_FALSE(localization->str(static_cast<LstrId>(750)).empty());
    EXPECT_NE(localization->str(static_cast<LstrId>(750)), localization->str(static_cast<LstrId>(749)));
    EXPECT_EQ(localization->str(LSTR_FMT_S_STOLE_D_ITEM), "%s stole %s!");
}

UNIT_TEST(MM8Localization, GlobalIdPastTheTableThrows) {
    // A global.txt id past the string table was written out of bounds.
    Localization localization;
    EXPECT_THROW(localization.initialize(GameTitle::MM7, "Global Text\t\r\n\r\n1000\tText\r\n", "", "", ""), std::out_of_range);
}

static std::vector<std::vector<std::string_view>> descriptionRows(std::string_view table) {
    std::vector<std::vector<std::string_view>> rows;
    for (const auto &line : table | std::views::split(std::string_view("\r\n")) | std::views::drop(1)) {
        if (line.empty())
            continue;
        auto &row = rows.emplace_back();
        for (const auto &column : std::string_view(line.begin(), line.end()) | std::views::split('\t'))
            row.emplace_back(column.begin(), column.end());
    }
    return rows;
}

UNIT_TEST(MM8Localization, AllClassSkillAndStatDescriptionsUseTheirNativePositions) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const auto localization = loadMm8Localization(*data);
    const Blob classes = data->textData("class.txt");
    const Blob skills = data->textData("skilldes.txt");
    const Blob stats = data->textData("stats.txt");
    const auto classRows = descriptionRows(classes.str());
    const auto skillRows = descriptionRows(skills.str());
    const auto statRows = descriptionRows(stats.str());
    ASSERT_EQ(classRows.size(), 36u);
    ASSERT_EQ(skillRows.size(), 39u);
    ASSERT_EQ(statRows.size(), 26u);
    for (int id = 0; id < 16; ++id) {
        SCOPED_TRACE(id);
        const auto type = mm8::engineClass(id);
        ASSERT_TRUE(type);
        ASSERT_GE(classRows[id].size(), 2u);
        EXPECT_TRUE(localization->classDescription(*type) == unquote(classRows[id][1]));
    }
    for (int id = 0; id < 39; ++id) {
        SCOPED_TRACE(id);
        const auto skill = mm8::engineSkill(id);
        ASSERT_TRUE(skill);
        ASSERT_GE(skillRows[id].size(), 6u);
        EXPECT_TRUE(localization->skillDescription(*skill) == unquote(skillRows[id][1]));
        EXPECT_TRUE(localization->skillDescriptionNormal(*skill) == unquote(skillRows[id][2]));
        EXPECT_TRUE(localization->skillDescriptionExpert(*skill) == unquote(skillRows[id][3]));
        EXPECT_TRUE(localization->skillDescriptionMaster(*skill) == unquote(skillRows[id][4]));
        EXPECT_TRUE(localization->skillDescriptionGrand(*skill) == unquote(skillRows[id][5]));
    }

    constexpr std::array getters = {
        &Localization::hpDescription, &Localization::armourClassDescription, &Localization::spDescription,
        &Localization::characterConditionDescription, &Localization::fastSpellDescription, &Localization::ageDescription,
        &Localization::levelDescription, &Localization::expDescription, &Localization::meleeAttackDescription,
        &Localization::meleeDamageDescription, &Localization::rangedAttackDescription, &Localization::rangedDamageDescription,
        &Localization::fireResistanceDescription, &Localization::airResistanceDescription, &Localization::waterResistanceDescription,
        &Localization::earthResistanceDescription, &Localization::mindResistanceDescription, &Localization::bodyResistanceDescription,
        &Localization::skillPointsDescription,
    };
    for (size_t id = 0; id < statRows.size(); ++id) {
        SCOPED_TRACE(id);
        ASSERT_GE(statRows[id].size(), 2u);
        const auto expected = unquote(statRows[id][1]);
        const auto &actual = id < 7 ? localization->attributeDescription(static_cast<Attribute>(id)) : (*localization.*getters[id - 7])();
        EXPECT_TRUE(actual == expected);
    }
}
