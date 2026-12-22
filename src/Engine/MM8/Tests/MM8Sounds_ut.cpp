#include <memory>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Data/SoundEnums.h"
#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Media/Audio/SoundList.h"

static constexpr std::pair<InterfaceSound, std::string_view> kCueSamples[] = {
    {INTERFACE_SOUND_GOLD, "gold01"},
    {INTERFACE_SOUND_START_TURN_BASED, "batllest"},
    {INTERFACE_SOUND_END_TURN_BASED, "batlleen"},
    {INTERFACE_SOUND_OPEN_CHEST, "openchest0101"},
    {INTERFACE_SOUND_DRINK, "drink"},
    {INTERFACE_SOUND_EAT, "eat"},
    {INTERFACE_SOUND_OPEN_BOOK, "openbook"},
    {INTERFACE_SOUND_CLOSE_BOOK, "closebook"},
    {INTERFACE_SOUND_TURN_PAGE_UP, "TurnPageU"},
    {INTERFACE_SOUND_TURN_PAGE_DOWN, "TurnPageD"},
    {INTERFACE_SOUND_FIZZLE, "fizzle"},
    {INTERFACE_SOUND_QUEST, "quest"},
};

static constexpr std::pair<SoundId, std::string_view> kArcomageSamples[] = {
    {SOUND_bricks_down, "bricks down"},
    {SOUND_bricks_up, "bricks up"},
    {SOUND_damage, "damage"},
    {SOUND_deal, "deal"},
    {SOUND_defeat, "defeat"},
    {SOUND_querry_up, "quarry up"},
    {SOUND_querry_down, "quarry down"},
    {SOUND_shuffle, "shuffle"},
    {SOUND_title, "title"},
    {SOUND_tower_up, "tower up"},
    {SOUND_typing, "typing"},
    {SOUND_victory, "victory"},
    {SOUND_wall_up, "wall up"},
};

static constexpr std::pair<SoundId, std::string_view> kSharedSamples[] = {
    {SOUND_chimes, "chimes"},
    {SOUND_splash, "splash"},
    {SOUND_star1, "star1"},
    {SOUND_star2, "star2"},
    {SOUND_star4, "star4"},
    {SOUND_eradicate, "eradicate"},
    {SOUND_eleccircle, "eleccircle"},
    {SOUND_teleport, "teleport"},
};

UNIT_TEST(MM8Sounds, InterfaceCuesKeepTheirSamples) {
    // MM8 renumbered MM7's interface cues, so MM7's gold number names an alarm bell in MM8's sound table.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    SoundList sounds;
    deserialize(data->textData("dsounds.bin"), &sounds, GameTitle::MM8);
    for (auto [cue, name] : kCueSamples) {
        const SoundInfo *mm7Number = sounds.soundInfo(vanillaInterfaceSound(cue));
        EXPECT_TRUE(!mm7Number || mm7Number->name != name) << name;
        const SoundInfo *native = sounds.soundInfo(mm8::nativeInterfaceSound(cue));
        ASSERT_NE(native, nullptr) << name;
        EXPECT_EQ(native->name, name);
    }
    const SoundInfo *alarm = sounds.soundInfo(SOUND_gold01);
    ASSERT_NE(alarm, nullptr);
    EXPECT_EQ(alarm->name, "Alarm Bell 1b");
}

UNIT_TEST(MM8Sounds, ArcomageSoundsKeepTheirSamples) {
    // MM8 Arcomage played MM7's numbers, so the title fanfare rang MM8's victory sample.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    SoundList sounds;
    deserialize(data->textData("dsounds.bin"), &sounds, GameTitle::MM8);
    for (auto [sound, name] : kArcomageSamples) {
        const SoundInfo *mm7Number = sounds.soundInfo(sound);
        EXPECT_TRUE(!mm7Number || mm7Number->name != name) << name;
        const SoundInfo *native = sounds.soundInfo(mm8::nativeArcomageSound(sound));
        ASSERT_NE(native, nullptr) << name;
        EXPECT_EQ(native->name, name);
    }
    const SoundInfo *victory = sounds.soundInfo(SOUND_title);
    ASSERT_NE(victory, nullptr);
    EXPECT_EQ(victory->name, "victory");
}

UNIT_TEST(MM8Sounds, SharedCuesKeepTheirSamples) {
    // Monster special attacks, teleports, splashes and chimes played MM7's numbers in MM8, which name no MM8 record.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    SoundList sounds;
    deserialize(data->textData("dsounds.bin"), &sounds, GameTitle::MM8);
    for (auto [sound, name] : kSharedSamples) {
        EXPECT_EQ(sounds.soundInfo(sound), nullptr) << name;
        const SoundInfo *native = sounds.soundInfo(mm8::nativeSharedSound(sound));
        ASSERT_NE(native, nullptr) << name;
        EXPECT_EQ(native->name, name);
    }
    EXPECT_EQ(sounds.soundInfo(SOUND_48), nullptr);
    EXPECT_EQ(mm8::nativeSharedSound(SOUND_48), SOUND_Invalid);
    EXPECT_EQ(mm8::nativeSharedSound(SOUND_metal_vs_metal03h), SOUND_metal_vs_metal03h);
}
