#include <array>
#include <optional>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ItemUse.h"
#include "Engine/Objects/Character.h"

#include "Utility/Segment.h"

UNIT_TEST(MM8ItemUse, OnlyFiveMiscItemsHaveAnAction) {
    // MM8 uses the Flute, Ogre Ear, Green Apple, Horseshoe and Enchanted Amulet, and refuses everything else.
    for (int id = 0; id <= 802; ++id) {
        mm8::MiscItemUse expected = mm8::MISC_ITEM_USE_NONE;
        switch (id) {
        case 634: expected = mm8::MISC_ITEM_USE_FLUTE; break;
        case 653: expected = mm8::MISC_ITEM_USE_OGRE_EAR; break;
        case 655: expected = mm8::MISC_ITEM_USE_GREEN_APPLE; break;
        case 656: expected = mm8::MISC_ITEM_USE_HORSESHOE; break;
        case 657: expected = mm8::MISC_ITEM_USE_ENCHANTED_AMULET; break;
        default: break;
        }
        EXPECT_EQ(mm8::miscItemUse(static_cast<ItemId>(id)), expected) << id;
    }
    for (ItemId legacy : {ITEM_GENIE_LAMP, ITEM_RED_APPLE, ITEM_QUEST_LUTE, ITEM_QUEST_FAERIE_PIPES, ITEM_HORSESHOE, ITEM_TEMPLE_IN_A_BOTTLE})
        EXPECT_EQ(mm8::miscItemUse(legacy), mm8::MISC_ITEM_USE_NONE) << std::to_underlying(legacy);
}

UNIT_TEST(MM8ItemUse, OnlyThreeReagentsAreEdible) {
    // MM8 eats Widowsweep Berries, Phima Root and Poppy Pod, and refuses every other reagent.
    for (ItemId id : Segment(ITEM_FIRST_REAGENT, ITEM_LAST_REAGENT)) {
        mm8::ReagentUse expected = mm8::REAGENT_USE_NONE;
        switch (std::to_underlying(id)) {
        case 200: expected = mm8::REAGENT_USE_HEAL; break;
        case 205: expected = mm8::REAGENT_USE_MANA; break;
        case 210: expected = mm8::REAGENT_USE_POISON; break;
        default: break;
        }
        EXPECT_EQ(mm8::reagentUse(id), expected) << std::to_underlying(id);
    }
}

UNIT_TEST(MM8ItemUse, FluteSoundFollowsTheCorrection) {
    // Vanilla MM8 plays the Heal sample for the Flute, the GrayFace correction plays the Flute's own.
    EXPECT_EQ(mm8::fluteSound(false), static_cast<SoundId>(135));
    EXPECT_EQ(mm8::fluteSound(true), static_cast<SoundId>(149));
}

UNIT_TEST(MM8ItemUse, OgreEarReactionDependsOnTheClassLine) {
    // Troll, minotaur, vampire and dragon lines react to the Ogre Ear differently from the other MM8 classes.
    for (Class classType : Segment(CLASS_FIRST_MM8, CLASS_LAST_MM8)) {
        const bool monstrous = classType == CLASS_MM8_TROLL || classType == CLASS_MM8_WAR_TROLL ||
                               classType == CLASS_MM8_MINOTAUR || classType == CLASS_MM8_MINOTAUR_LORD ||
                               classType == CLASS_MM8_VAMPIRE || classType == CLASS_MM8_NOSFERATU ||
                               classType == CLASS_MM8_DRAGON || classType == CLASS_MM8_GREAT_WYRM;
        const mm8::ClassFormIdentity identity{*mm8::nativeClass(classType), std::nullopt};
        EXPECT_EQ(mm8::ogreEarReaction(identity), monstrous ? SPEECH_SKILL_INCREASE : SPEECH_SP_DRAINED) << std::to_underlying(classType);
    }
}

UNIT_TEST(MM8ItemUse, OgreEarReactionFollowsARegisteredFormsNativeShadow) {
    // A registered class form reacts to the Ogre Ear as its native wire shadow, whatever the form is.
    const mm8::ClassFormRef form{"test.forms:ear", 1};
    EXPECT_EQ(mm8::ogreEarReaction({*mm8::nativeClass(CLASS_MM8_KNIGHT), form}), SPEECH_SP_DRAINED);
    EXPECT_EQ(mm8::ogreEarReaction({*mm8::nativeClass(CLASS_MM8_DRAGON), form}), SPEECH_SKILL_INCREASE);
}

UNIT_TEST(MM8ItemUse, AmuletCalendar) {
    // The Enchanted Amulet's reward follows the month and its curse follows the day of the month.
    const std::array<Attribute, 7> attributes = {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE,
                                                 ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK};
    for (int month = 0; month < 7; ++month) {
        EXPECT_EQ(mm8::amuletMonth(month).reward, mm8::AMULET_REWARD_ATTRIBUTE);
        EXPECT_EQ(mm8::amuletMonth(month).attribute, attributes[month]);
        EXPECT_EQ(mm8::amuletMonth(month).amountPerWeek, 1);
    }
    EXPECT_EQ(mm8::amuletMonth(7).reward, mm8::AMULET_REWARD_GOLD);
    EXPECT_EQ(mm8::amuletMonth(7).amountPerWeek, 1000);
    EXPECT_EQ(mm8::amuletMonth(8).reward, mm8::AMULET_REWARD_FOOD);
    EXPECT_EQ(mm8::amuletMonth(8).amountPerWeek, 5);
    EXPECT_EQ(mm8::amuletMonth(9).reward, mm8::AMULET_REWARD_SKILL_POINTS);
    EXPECT_EQ(mm8::amuletMonth(9).amountPerWeek, 2);
    EXPECT_EQ(mm8::amuletMonth(10).reward, mm8::AMULET_REWARD_EXPERIENCE);
    EXPECT_EQ(mm8::amuletMonth(10).amountPerWeek, 2500);
    EXPECT_EQ(mm8::amuletMonth(11).reward, mm8::AMULET_REWARD_RESISTANCE);
    EXPECT_EQ(mm8::amuletMonth(11).amountPerWeek, 1);

    const auto resistances = mm8::amuletResistances();
    ASSERT_EQ(resistances.size(), 6u);
    EXPECT_EQ(resistances[0].school, MAGIC_SCHOOL_FIRE);
    EXPECT_EQ(resistances[0].base, &Character::sResFireBase);
    EXPECT_EQ(resistances[1].school, MAGIC_SCHOOL_AIR);
    EXPECT_EQ(resistances[1].base, &Character::sResAirBase);
    EXPECT_EQ(resistances[2].school, MAGIC_SCHOOL_WATER);
    EXPECT_EQ(resistances[2].base, &Character::sResWaterBase);
    EXPECT_EQ(resistances[3].school, MAGIC_SCHOOL_EARTH);
    EXPECT_EQ(resistances[3].base, &Character::sResEarthBase);
    EXPECT_EQ(resistances[4].school, MAGIC_SCHOOL_MIND);
    EXPECT_EQ(resistances[4].base, &Character::sResMindBase);
    EXPECT_EQ(resistances[5].school, MAGIC_SCHOOL_BODY);
    EXPECT_EQ(resistances[5].base, &Character::sResBodyBase);

    for (int day = 0; day < 28; ++day) {
        std::optional<Condition> expected;
        if (day == 6 || day == 20)
            expected = CONDITION_ERADICATED;
        else if (day == 12 || day == 26)
            expected = CONDITION_DEAD;
        else if (day == 4 || day == 25)
            expected = CONDITION_PETRIFIED;
        EXPECT_EQ(mm8::amuletCurse(day), expected) << day;
    }
}
