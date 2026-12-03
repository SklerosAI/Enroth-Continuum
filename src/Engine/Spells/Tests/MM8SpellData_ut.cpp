#include <array>
#include <memory>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Spells/Spells.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

static mm8::Executable ownedExecutable(const MM8TestData &data) {
    return mm8::Executable(data.read("mm8-rel.exe"));
}

UNIT_TEST(MM8SpellData, RulesReachEngineSpells) {
    // MM8 casts paid MM7's costs and rolled MM7's damage, and its own spells had no costs at all.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    const SpellData mm7Telepathy = pSpellDatas[SPELL_MIND_TELEPATHY];
    const SpellData mm7RockBlast = pSpellDatas[SPELL_EARTH_ROCK_BLAST];

    mm8::loadSpellRules(mm8::decodeSpellRules(ownedExecutable(*data)));

    EXPECT_EQ(mm7Telepathy.mana_per_skill[MASTERY_NOVICE], 4);
    EXPECT_EQ(pSpellDatas[SPELL_MIND_TELEPATHY].mana_per_skill[MASTERY_NOVICE], 1); // MM8 number 56.
    EXPECT_EQ(pSpellDatas[SPELL_MIND_TELEPATHY].recovery_per_skill[MASTERY_GRANDMASTER], Duration::fromTicks(80));
    EXPECT_EQ(pSpellDatas[SPELL_MIND_REMOVE_FEAR].mana_per_skill[MASTERY_NOVICE], 2); // MM8 number 57.
    EXPECT_EQ(pSpellDatas[SPELL_MIND_MIND_BLAST].mana_per_skill[MASTERY_NOVICE], 4); // MM8 number 59.

    EXPECT_EQ(mm7RockBlast.baseDamage, 0);
    EXPECT_EQ(mm7RockBlast.bonusSkillDamage, 8);
    EXPECT_EQ(pSpellDatas[SPELL_EARTH_ROCK_BLAST].baseDamage, 10);
    EXPECT_EQ(pSpellDatas[SPELL_EARTH_ROCK_BLAST].bonusSkillDamage, 10);

    EXPECT_EQ(pSpellDatas[SPELL_LIGHT_SUMMON_WISP].mana_per_skill[MASTERY_GRANDMASTER], 25);
    EXPECT_EQ(pSpellDatas[SPELL_LIGHT_SUMMON_WISP].recovery_per_skill[MASTERY_NOVICE], Duration::fromTicks(140));
    EXPECT_EQ(pSpellDatas[SPELL_DARK_DARK_GRASP].mana_per_skill[MASTERY_MASTER], 45);
    EXPECT_EQ(pSpellDatas[SPELL_DARK_ELF_GLAMOUR].mana_per_skill[MASTERY_NOVICE], 5);
    EXPECT_EQ(pSpellDatas[SPELL_DARK_ELF_DARKFIRE_BOLT].bonusSkillDamage, 17);
    EXPECT_EQ(pSpellDatas[SPELL_VAMPIRE_LIFEDRAIN].recovery_per_skill[MASTERY_NOVICE], Duration::fromTicks(100));
    EXPECT_EQ(pSpellDatas[SPELL_VAMPIRE_LIFEDRAIN].recovery_per_skill[MASTERY_EXPERT], Duration::fromTicks(90));
    EXPECT_EQ(pSpellDatas[SPELL_DRAGON_FLIGHT].mana_per_skill[MASTERY_NOVICE], 15);
    EXPECT_EQ(pSpellDatas[SPELL_DRAGON_FLIGHT].recovery_per_skill[MASTERY_GRANDMASTER], Duration::fromTicks(250));
    EXPECT_EQ(pSpellDatas[SPELL_DRAGON_WING_BUFFET].mana_per_skill[MASTERY_GRANDMASTER], 30);

    EXPECT_EQ(pSpellDatas[SPELL_DARK_SACRIFICE].recovery_per_skill[MASTERY_NOVICE], Duration::fromTicks(200)); // MM7's, MM8 has no Sacrifice.
}

UNIT_TEST(MM8SpellData, RulesRefuseOversizedDamage) {
    // A damage value past what SpellData holds is refused instead of wrapping.
    std::array<mm8::SpellRule, mm8::kSpellRowCount> rules = {};
    rules[2].damageDiceSides = 128;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    EXPECT_THROW(mm8::loadSpellRules(rules), Exception);
}

UNIT_TEST(MM8SpellData, PresentationByMM8Number) {
    // MM8 casts took the sprite and sound of the engine spell id, which for MM8's reordered and own spells is another
    // spell's row or no row at all.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::SpellPresentation presentation = mm8::decodeSpellPresentation(ownedExecutable(*data));

    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_FIRE_FIRE_BOLT), static_cast<SoundId>(10010));
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_FIRE_FIRE_BOLT), SPRITE_SPELL_FIRE_FIRE_BOLT);
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_MIND_TELEPATHY), static_cast<SoundId>(15000));
    EXPECT_NE(SpellSoundIds[SPELL_MIND_TELEPATHY], 15000);
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_MIND_TELEPATHY), static_cast<SpriteId>(6000));
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_MIND_MIND_BLAST), static_cast<SoundId>(15030));
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_MIND_MIND_BLAST), static_cast<SpriteId>(6030));
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_LIGHT_SUMMON_WISP), static_cast<SpriteId>(8040));
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_DARK_DARK_GRASP), static_cast<SoundId>(18070));
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_DARK_ELF_GLAMOUR), static_cast<SoundId>(19000));
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_VAMPIRE_LIFEDRAIN), static_cast<SoundId>(20000));
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_VAMPIRE_LIFEDRAIN), static_cast<SpriteId>(11000));
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_DRAGON_WING_BUFFET), static_cast<SpriteId>(12030));

    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_BOW_ARROW), SpellSpriteMapping[SPELL_BOW_ARROW]);
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_BLASTER_PROJECTILE), SpellSpriteMapping[SPELL_BLASTER_PROJECTILE]);
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_BOW_ARROW), static_cast<SoundId>(SpellSoundIds[SPELL_BOW_ARROW]));

    EXPECT_THROW(mm8::spriteForSpell(presentation, SPELL_LIGHT_SUMMON_ELEMENTAL), Exception);
    EXPECT_THROW(mm8::soundForSpell(presentation, SPELL_DARK_SACRIFICE), Exception);
}

UNIT_TEST(MM8SpellData, CannonPresentationUsesItsNativeObjectAndOwnedSoundWithoutBookAdmission) {
    mm8::SpellPresentation presentation;
    presentation.objects[118] = 9998; // Native118 is an unused racial row, not semantic118's projectile.
    presentation.objects[136] = 560;
    presentation.sounds[118] = 9997;
    EXPECT_EQ(mm8::spriteForSpell(presentation, SPELL_MM8_CANNONBALL), SPRITE_560);
    EXPECT_EQ(mm8::soundForSpell(presentation, SPELL_MM8_CANNONBALL), static_cast<SoundId>(3));
    EXPECT_FALSE(mm8::engineSpell(136));
    EXPECT_FALSE(mm8::nativeSpellNumber(SPELL_MM8_CANNONBALL));
}
