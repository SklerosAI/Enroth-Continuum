#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Spells/Spells.h"

#include "Utility/Exception.h"
#include "Utility/System/Path.h"

static constexpr std::uint32_t kDataAddress = 0x4F2000;
static constexpr std::uint32_t kDataSize = 0xF000;

static mm8::SpellPresentation decode(const std::string &data) {
    Blob image = makeSyntheticPe(0x38A317B0, 0xC1D000, kDataAddress, Blob::fromString(data), kDataSize);
    return mm8::decodeSpellPresentation(mm8::Executable(std::move(image).withDisplayPath("test/MM8-Rel.exe")));
}

UNIT_TEST(MM8SpellPresentation, DecodesBySpellNumber) {
    // Sounds and objects are read by MM8's spell numbers, and a negative id is refused.
    std::string data(kDataSize, '\0');
    auto at = [&](std::uint32_t address) -> char & { return data[address - kDataAddress]; };
    at(0x50012E + 2 * 4) = 7; // Sound of spell 5.
    at(0x4F6638 + 4 * 136) = 9; // Object of row 137.

    mm8::SpellPresentation presentation = decode(data);
    EXPECT_EQ(presentation.sounds[5], 7);
    EXPECT_EQ(presentation.objects[137], 9);

    at(0x50012E + 2 * 131 + 1) = '\x80';
    EXPECT_THROW((void) decode(data), Exception);
}

UNIT_TEST(MM8SpellPresentation, OwnedMatchesMM7) {
    // MM8-Rel.exe keeps MM7's sound and object ids for spell numbers 1 to 99 and MM7's first three projectiles, so the
    // Mind spells MM8 reorders get the ids of the slot they take, not MM7's ids for the same spell.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const mm8::SpellPresentation presentation = mm8::decodeSpellPresentation(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    for (int native = 1; native <= 99; native++) {
        SCOPED_TRACE(native);
        const SpellId mm7Spell = static_cast<SpellId>(native);
        EXPECT_EQ(presentation.sounds[native], SpellSoundIds[mm7Spell]);
        EXPECT_EQ(presentation.objects[native], std::to_underlying(SpellSpriteMapping[mm7Spell]));
    }
    for (int native : {56, 57, 59}) {
        SCOPED_TRACE(native);
        const SpellId spell = *mm8::engineSpell(native);
        EXPECT_NE(presentation.sounds[native], SpellSoundIds[spell]);
        EXPECT_NE(presentation.objects[native], std::to_underlying(SpellSpriteMapping[spell]));
    }

    EXPECT_EQ(presentation.sounds[0], 0);
    EXPECT_EQ(presentation.objects[0], 0);
    EXPECT_EQ(presentation.sounds[100], 19000); // Glamour, the first Dark Elf spell.
    EXPECT_EQ(presentation.objects[100], 10000);
    EXPECT_EQ(presentation.sounds[104], 19040); // An unused racial slot.
    EXPECT_EQ(presentation.sounds[132], 21100);
    EXPECT_EQ(presentation.objects[132], 12100);
    EXPECT_EQ(presentation.objects[133], std::to_underlying(SpellSpriteMapping[SPELL_BOW_ARROW]));
    EXPECT_EQ(presentation.objects[134], std::to_underlying(SpellSpriteMapping[SPELL_101]));
    EXPECT_EQ(presentation.objects[135], std::to_underlying(SpellSpriteMapping[SPELL_BLASTER_PROJECTILE]));
    EXPECT_EQ(presentation.objects[136], std::to_underlying(SPRITE_560));
    EXPECT_EQ(presentation.objects[137], std::to_underlying(SPRITE_SPELL_FIRE_FIRE_BOLT)); // The Dragon classes' ranged attack.
}
