#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Spells/Spells.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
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

static Blob acidBurstSource(std::string_view school) {
    return Blob::fromString("header\r\nheader\r\n29\tx\tSynthetic acid\t" + std::string(school) +
        "\tacid\tdescription\tbasic\texpert\tmaster\tgrandmaster\t\t\r\n"
        "28\tx\tSynthetic neighbor\tnone\tneighbor\tdescription\tbasic\texpert\tmaster\tgrandmaster\t\t\r\n");
}

UNIT_TEST(MM8SpellData, UnknownSpellProviderRetainsItsAcidBurstTagRegardlessOfCorrectionOption) {
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    const std::array cases = {std::pair{"none", DAMAGE_PHYSICAL}, std::pair{"NoNe", DAMAGE_PHYSICAL},
        std::pair{"none ", DAMAGE_PHYSICAL}, std::pair{"\"none\"", DAMAGE_PHYSICAL}, std::pair{"unknown", DAMAGE_PHYSICAL},
        std::pair{"water", DAMAGE_WATER}, std::pair{"body", DAMAGE_BODY}, std::pair{"fire", DAMAGE_FIRE}, std::pair{"magic", DAMAGE_MAGIC}};
    for (GameTitle title : {GameTitle::MM7, GameTitle::MM8})
        for (bool fixed : {false, true})
            for (const auto &[tag, native] : cases) {
                SCOPED_TRACE(tag);
                SCOPED_TRACE(fixed);
                SCOPED_TRACE(std::to_underlying(title));
                SpellStats parsed;
                parsed.Initialize(acidBurstSource(tag), title, fixed);
                EXPECT_EQ(parsed.pInfos[SPELL_WATER_ACID_BURST].damageType, native);
                EXPECT_EQ(parsed.pInfos[static_cast<SpellId>(28)].damageType, DAMAGE_PHYSICAL);
            }
    SpellStats nativeCaller;
    nativeCaller.Initialize(acidBurstSource("none"), GameTitle::MM8);
    EXPECT_EQ(nativeCaller.pInfos[SPELL_WATER_ACID_BURST].damageType, DAMAGE_PHYSICAL); // Pure existing callers opt in explicitly.
}

UNIT_TEST(MM8SpellData, OwnedAcidBurstSourceRetainsPhysicalOffAndUsesWaterOn) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    const Blob source = data->textData("spells.txt");
    SpellStats native;
    SpellStats patched;
    native.Initialize(source, GameTitle::MM8, false);
    patched.Initialize(source, GameTitle::MM8, true);
    EXPECT_EQ(native.pInfos[SPELL_WATER_ACID_BURST].damageType, DAMAGE_PHYSICAL);
    EXPECT_EQ(patched.pInfos[SPELL_WATER_ACID_BURST].damageType, DAMAGE_WATER);
    for (SpellId spell : native.pInfos.indices())
        if (spell != SPELL_WATER_ACID_BURST)
            EXPECT_EQ(native.pInfos[spell].damageType, patched.pInfos[spell].damageType) << std::to_underlying(spell);
}

UNIT_TEST(MM8SpellData, UnrecognizedProviderKeepsExplicitTargetFlagsAndDescriptionWording) {
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    pSpellDatas[SPELL_WATER_POISON_SPRAY].flags = {};
    pSpellDatas[SPELL_LIGHT_DAY_OF_PROTECTION].flags = {};
    const auto row = [](SpellId id, std::string_view flags, std::string_view description) {
        return std::to_string(std::to_underlying(id)) + "\tx\tCustom spell\tdark\tcustom\t" + std::string(description) +
            "\tbasic\texpert\tmaster\tgrandmaster\t" + std::string(flags) + "\t\r\n";
    };
    const Blob source = Blob::fromString("header\r\nheader\r\n" +
        row(SPELL_WATER_POISON_SPRAY, "", "custom source") +
        row(SPELL_LIGHT_DAY_OF_PROTECTION, "x", "custom target") +
        row(SPELL_DARK_CONTROL_UNDEAD, "", "Custom Mind Magic wording"));
    SpellStats parsed;
    parsed.Initialize(source, GameTitle::MM8, true);
    EXPECT_FALSE(pSpellDatas[SPELL_WATER_POISON_SPRAY].flags & SPELL_SHIFT_CLICK_CASTABLE);
    EXPECT_TRUE(pSpellDatas[SPELL_LIGHT_DAY_OF_PROTECTION].flags & SPELL_SHIFT_CLICK_CASTABLE);
    EXPECT_EQ(parsed.pInfos[SPELL_DARK_CONTROL_UNDEAD].pDescription, "Custom Mind Magic wording");
}

UNIT_TEST(MM8SpellData, ChangedOwnedProviderDoesNotInheritOriginalOnlyCorrections) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    const Blob source = data->textData("spells.txt");
    // An added section header remains valid table input but makes this a distinct selected provider.
    const Blob modified = Blob::fromString(std::string(source.str()) + "\r\n\tCustom provider section\r\n");
    SpellStats parsed;
    parsed.Initialize(modified, GameTitle::MM8, true);
    EXPECT_EQ(parsed.pInfos[SPELL_WATER_ACID_BURST].damageType, DAMAGE_PHYSICAL);
}

UNIT_TEST(MM8SpellData, PsychicNumericProjectionAndLaterOverrideStayIndependentOfOriginalAndCustomTextProviders) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    const auto original = ownedExecutable(*data);
    const std::string text(data->textData("spells.txt").str());
    const size_t row = text.find("\r\n65\t");
    ASSERT_NE(row, std::string::npos);
    size_t school = row + 2;
    for (int field = 0; field < 3; ++field) {
        school = text.find('\t', school);
        ASSERT_NE(school, std::string::npos);
        ++school;
    }
    const size_t end = text.find('\t', school);
    ASSERT_NE(end, std::string::npos);
    std::string customText = text;
    customText.replace(school, end - school, "fire");
    for (bool fixed : {false, true}) {
        auto selected = mm8::decodeSpellRules(original, fixed);
        for (bool laterOverride : {false, true}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(laterOverride);
            if (laterOverride)
                selected[65].damageDiceSides = 5;
            mm8::loadSpellRules(selected);
            const auto numeric = pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK];
            for (bool custom : {false, true}) {
                SCOPED_TRACE(custom);
                SpellStats parsed;
                parsed.Initialize(Blob::fromString(custom ? customText : text), GameTitle::MM8);
                EXPECT_EQ(parsed.pInfos[SPELL_MIND_PSYCHIC_SHOCK].damageType, custom ? DAMAGE_FIRE : DAMAGE_MIND);
                EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].baseDamage, 12);
                EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].bonusSkillDamage, laterOverride ? 5 : fixed ? 12 : 1);
                EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].mana_per_skill, numeric.mana_per_skill);
                EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].recovery_per_skill, numeric.recovery_per_skill);
            }
        }
    }
}
