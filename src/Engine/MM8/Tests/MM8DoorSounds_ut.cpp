#include <memory>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Data/SoundEnums.h"
#include "Engine/GameTitle.h"
#include "Engine/MapEnums.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Media/Audio/SoundList.h"

UNIT_TEST(MM8DoorSounds, EveryMapsDoorSoundIsADoorInMM8sSoundTable) {
    // MM8 doors played MM7's sound ids, which name wind and battle cries in MM8's sound table.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const mm8::Executable exe(data->read("mm8-rel.exe"));
    SoundList sounds;
    deserialize(data->textData("dsounds.bin"), &sounds, GameTitle::MM8);
    for (int map = 1; map <= 61; ++map) {
        const SoundId moving = mm8::nativeDoorSound(exe, static_cast<MapId>(map));
        if (map == 53) { // d42, the one map whose doors are silent.
            EXPECT_EQ(moving, SOUND_Invalid);
            continue;
        }
        const SoundInfo *start = sounds.soundInfo(moving);
        const SoundInfo *stop = sounds.soundInfo(static_cast<SoundId>(std::to_underlying(moving) + 1));
        ASSERT_NE(start, nullptr) << map;
        ASSERT_NE(stop, nullptr) << map;
        EXPECT_TRUE(start->name.contains(" door0")) << map;
        EXPECT_TRUE(stop->name.starts_with("dr_lock") || stop->name.contains("doorclse")) << map;
    }
}
