#include <memory>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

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

