#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8DataFixes.h"
#include "Engine/MM8/MM8MonsterPalettes.h"
#include "Engine/MM8/MM8QuestDataFixes.h"
#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Format.h"

namespace {
enum class QuestFix {
    HeartDepartureRewards, GuardReload, DragonTopic, CauriRescue, DysonRecruitment, TrashPerception, EntranceFacing,
    SecretPerception, BlackmailWererats, GuardCalm, RavenshoreEvents, SilverDustCargo, CargoRefusal, TempleProphecies,
    TrollHomeClearing, WyvernHornPrice, Count
};
using QuestFixes = std::array<bool, static_cast<size_t>(QuestFix::Count)>;

std::optional<std::string> patch(std::string_view file, std::string_view bytes, const QuestFixes &on) {
    return mm8::patchedQuestDataFile(GameTitle::MM8, file, bytes, on[0], on[1], on[2], on[3], on[4], on[5], on[6], on[7],
                                     on[8], on[9], on[10], on[11], on[12], on[13], on[14], on[15]);
}

QuestFixes only(QuestFix fix) {
    QuestFixes result = {};
    result[static_cast<size_t>(fix)] = true;
    return result;
}

struct CorrectedScript {
    std::string_view name;
    QuestFix fix;
};

constexpr CorrectedScript correctedScripts[] = {
    {"d05.evt", QuestFix::TempleProphecies},
    {"d07.evt", QuestFix::GuardReload},
    {"d16.evt", QuestFix::DragonTopic},
    {"d16.evt", QuestFix::GuardReload},
    {"d17.evt", QuestFix::GuardReload},
    {"d19.evt", QuestFix::DysonRecruitment},
    {"d19.evt", QuestFix::GuardCalm},
    {"d19.evt", QuestFix::GuardReload},
    {"d22.evt", QuestFix::GuardCalm},
    {"d22.evt", QuestFix::GuardReload},
    {"d27.evt", QuestFix::HeartDepartureRewards},
    {"d29.evt", QuestFix::HeartDepartureRewards},
    {"global.evt", QuestFix::BlackmailWererats},
    {"global.evt", QuestFix::CargoRefusal},
    {"global.evt", QuestFix::CauriRescue},
    {"global.evt", QuestFix::SilverDustCargo},
    {"global.evt", QuestFix::WyvernHornPrice},
    {"out01.evt", QuestFix::EntranceFacing},
    {"out01.evt", QuestFix::SecretPerception},
    {"out02.evt", QuestFix::RavenshoreEvents},
    {"out02.evt", QuestFix::SecretPerception},
    {"out03.evt", QuestFix::EntranceFacing},
    {"out03.evt", QuestFix::SecretPerception},
    {"out04.evt", QuestFix::SecretPerception},
    {"out06.evt", QuestFix::SecretPerception},
    {"out07.evt", QuestFix::CauriRescue},
    {"out07.evt", QuestFix::TrollHomeClearing},
};

std::optional<Palette> lodPalette(const LodReader &bitmaps, int paletteId) {
    const std::string name = fmt::format("pal{:03}", paletteId);
    if (!bitmaps.exists(name))
        return std::nullopt;
    return lod::decodeImage(bitmaps.read(name)).palette;
}

int framePalette(std::string_view table, int frame) {
    const size_t offset = 8 + frame * 60 + 50;
    return static_cast<unsigned char>(table[offset]) | (static_cast<unsigned char>(table[offset + 1]) << 8);
}
} // namespace

UNIT_TEST(MM8OverlayPolicy, EveryCorrectedScriptIsRecognizedOnlyAsShipped) {
    // Each enabled correction recognizes the original and leaves a script with a new event alone.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    for (const CorrectedScript &script : correctedScripts) {
        SCOPED_TRACE(script.name);
        SCOPED_TRACE(static_cast<int>(script.fix));
        const std::string original(data->textData(script.name).str());
        ASSERT_FALSE(original.empty());
        const QuestFixes enabled = only(script.fix);
        const auto corrected = patch(script.name, original, enabled);
        ASSERT_TRUE(corrected);
        EXPECT_NE(*corrected, original);
        EXPECT_FALSE(patch(script.name, original, {}));
        for (size_t at : {size_t{0}, original.size() / 2, original.size() - 1}) {
            std::string modified = original;
            modified[at] ^= 1;
            EXPECT_FALSE(patch(script.name, modified, enabled)) << at;
        }
        const std::string modified = original + std::string("\x05\xfe\xff\x01\x01\x00", 6); // Exit in a separate event.
        EXPECT_FALSE(patch(script.name, modified, enabled));
    }
    QuestFixes all;
    all.fill(true);
    const std::string original(data->textData("global.evt").str());
    const std::string modified = original + std::string("\x05\xfe\xff\x01\x01\x00", 6);
    EXPECT_FALSE(patch("global.evt", modified, all));
}

UNIT_TEST(MM8OverlayPolicy, StandaloneCorrectionsLeaveChangedTablesAlone) {
    // The Juggernaut radius and trash Perception corrections only replace the shipped monster list and global script.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    for (std::string_view file : {"dmonlist.bin", "global.evt"}) {
        SCOPED_TRACE(file);
        const std::string original(data->textData(file).str());
        EXPECT_TRUE(mm8::patchedDataFile(GameTitle::MM8, file, original, true, true));
        for (size_t at : {size_t{0}, original.size() / 2}) {
            std::string modified = original;
            modified[at] ^= 1;
            EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, file, modified, true, true)) << at;
        }
    }
}

UNIT_TEST(MM8OverlayPolicy, MonsterFramesAModChangedKeepTheirPalette) {
    // A frame table row that no longer names the shipped shared palette is left as supplied, and the other rows of
    // the same monster are still pointed at their recoloured palette.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const std::string original(data->textData("dsft.bin").str());
    const std::unordered_map<int, Palette> palettes =
        mm8::monsterPalettes(GameTitle::MM8, original, [&](int paletteId) { return lodPalette(bitmaps, paletteId); });
    const std::optional<std::string> shipped = mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", original, palettes);
    ASSERT_TRUE(shipped);
    const int frameCount = static_cast<unsigned char>(original[0]) | (static_cast<unsigned char>(original[1]) << 8);
    int moddedFrame = -1;
    for (int frame = 0; frame < frameCount && moddedFrame < 0; ++frame)
        if (framePalette(*shipped, frame) != framePalette(original, frame))
            moddedFrame = frame;
    ASSERT_GE(moddedFrame, 0);

    std::string modded = original;
    const size_t offset = 8 + moddedFrame * 60 + 50;
    modded[offset] = 1; // A palette id no monster variant shares.
    modded[offset + 1] = 0;
    const std::optional<std::string> fixed = mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", modded, palettes);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(framePalette(*fixed, moddedFrame), 1);
    for (int frame = 0; frame < frameCount; ++frame)
        if (frame != moddedFrame)
            EXPECT_EQ(framePalette(*fixed, frame), framePalette(*shipped, frame)) << "frame " << frame;
}
