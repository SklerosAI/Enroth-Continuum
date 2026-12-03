#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterPresentation.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodSnapshots.h"
#include "Library/Serialization/Serialization.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"

static Blob sourceOrderGames() {
    LodHeader header;
    header.signature = "LOD";
    header.version = toString(LOD_VERSION_MM6_GAME);
    header.numDirectories = 1;
    LodEntry root;
    root.name = "maps";
    root.dataOffset = sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6);
    root.dataSize = 3 * sizeof(LodEntry_MM6) + 3;
    root.numItems = 3;
    Blob bytes;
    BlobOutputStream stream(&bytes);
    serialize(header, &stream, tags::via<LodHeader_MM6>);
    serialize(root, &stream, tags::via<LodEntry_MM6>);
    const std::array names = {"Zeta.odm", "Alpha.blv", "Zeta.ddm"};
    for (size_t i = 0; i < names.size(); ++i) {
        LodEntry entry;
        entry.name = names[i];
        entry.dataOffset = 3 * sizeof(LodEntry_MM6) + i;
        entry.dataSize = 1;
        serialize(entry, &stream, tags::via<LodEntry_MM6>);
    }
    stream.write("XYZ");
    stream.close();
    return bytes;
}

static PortraitFrameTable portraitFrames() {
    PortraitFrameTable result;
    result.pFrames.resize(25);
    for (auto &frame : result.pFrames)
        frame.textureIndex = 1;
    result.pFrames[1].portrait = PORTRAIT_NORMAL;
    const std::array portraits = {PORTRAIT_TALK, PORTRAIT_MOUTH_OPEN_WIDE, PORTRAIT_MOUTH_OPEN_A, PORTRAIT_MOUTH_OPEN_O};
    for (size_t i = 0; i < portraits.size(); ++i) {
        auto &frame = result.pFrames[21 + i];
        frame.portrait = portraits[i];
        frame.frameLength = 64_ticks;
        frame.animationLength = 64_ticks;
    }
    return result;
}

UNIT_TEST(MM8CharacterResources, MapBindingsKeepOriginalArchiveOrderAndOwnTheirSourceNames) {
    LodReader games(sourceOrderGames());
    MapTable maps;
    maps.pInfos[static_cast<MapId>(7)].fileName = "ZETA.odm";
    maps.pInfos[static_cast<MapId>(2)].fileName = "alpha.blv";
    auto context = makeMM8BeaconContext(GameTitle::MM8, games, maps);
    EXPECT_EQ(games.ls(), (std::vector<std::string>{"alpha.blv", "zeta.ddm", "zeta.odm"}));
    EXPECT_EQ(context.runtimeMap(static_cast<MapId>(7)).nativeIndex, 0);
    EXPECT_EQ(context.runtimeMap(static_cast<MapId>(2)).nativeIndex, 1);
    games.close();
    maps.pInfos[static_cast<MapId>(7)].fileName = "changed.odm";
    EXPECT_EQ(context.nativeMap(0).filename, "zeta.odm");
    EXPECT_EQ(context.nativeMap(1).mapId, static_cast<MapId>(2));
    EXPECT_THROW(context.nativeMap(2), Exception); // Delta payload is not a base-map binding.
}

UNIT_TEST(MM8CharacterResources, MissingOrAliasedBaseMapsAndForeignTitlesRefuse) {
    LodReader games(sourceOrderGames());
    MapTable maps;
    maps.pInfos[static_cast<MapId>(1)].fileName = "missing.blv";
    EXPECT_THROW(makeMM8BeaconContext(GameTitle::MM8, games, maps), Exception);
    maps.pInfos[static_cast<MapId>(1)].fileName = "alpha.blv";
    maps.pInfos[static_cast<MapId>(2)].fileName = "ALPHA.blv";
    EXPECT_THROW(makeMM8BeaconContext(GameTitle::MM8, games, maps), Exception);
    maps.pInfos[static_cast<MapId>(2)].fileName.clear();
    EXPECT_THROW(makeMM8BeaconContext(GameTitle::MM7, games, maps), Exception);
    games.close();
    EXPECT_THROW(makeMM8BeaconContext(GameTitle::MM8, games, maps), Exception);
}

UNIT_TEST(MM8CharacterResources, PortraitProviderChecksActualTexturesHeadsAndDurations) {
    auto frames = portraitFrames();
    EXPECT_NO_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, frames));
    EXPECT_THROW(makeMM8CharacterPresentationContext(GameTitle::MM7, frames), Exception);
    frames.pFrames[24].textureIndex = 57;
    EXPECT_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, frames), Exception);
    frames = portraitFrames();
    frames.pFrames[24].portrait = PORTRAIT_NORMAL;
    EXPECT_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, frames), Exception);
    frames = portraitFrames();
    frames.pFrames[24].frameLength = 56_ticks;
    EXPECT_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, frames), Exception);
    frames = portraitFrames();
    frames.pFrames[24].animationLength = 0_ticks;
    EXPECT_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, frames), Exception);
}

UNIT_TEST(MM8CharacterResources, SpecialDeadAndEradicatedPortraitsDoNotRequireAnimationHeads) {
    const auto context = makeMM8CharacterPresentationContext(GameTitle::MM8, portraitFrames());
    for (PortraitId portrait : {PORTRAIT_DEAD, PORTRAIT_ERADICATED}) {
        Character source;
        source.portrait = portrait;
        source.portraitTimePassed = 0_ticks;
        source.portraitTimeLength = 0_ticks;
        source.portraitImageIndex = 0;
        const auto fields = captureMM8CharacterPresentation(source, context);
        EXPECT_EQ(fields.expression, portrait == PORTRAIT_DEAD ? 98 : 99);
        Character restored;
        applyMM8CharacterPresentation(fields, context, &restored);
        EXPECT_EQ(restored.portrait, portrait);
        EXPECT_EQ(restored.portraitTimePassed, 0_ticks);
        EXPECT_EQ(restored.portraitTimeLength, 0_ticks);
        EXPECT_EQ(captureMM8CharacterPresentation(restored, context).expression, fields.expression);
    }
    Character unknown;
    unknown.portrait = static_cast<PortraitId>(97);
    EXPECT_THROW(captureMM8CharacterPresentation(unknown, context), Exception);
}
