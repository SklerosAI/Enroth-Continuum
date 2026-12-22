#include "MM8ArenaTorch.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/DecorationTable.h"

#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

std::unique_ptr<mm8::ArenaTorch> mm8::loadArenaTorch(PathView root) {
    NativeFileSystem native(root);
    LowercaseFileSystem files(&native);
    GameResourceArchive events;
    events.open(files, GameTitle::MM7, GameResourceRole::TABLES_AND_EVENTS);

    DecorationTable decorations;
    deserialize(lod::decodeMaybeCompressed(events.read("ddeclist.bin")), &decorations, GameTitle::MM7);
    const DecorationId id = decorations.decorationId(arenaTorchName);
    if (id == DECORATION_NULL)
        throw Exception("MM7's decoration list has no {}", arenaTorchName);
    SpriteFrameTable frames;
    deserialize(lod::decodeMaybeCompressed(events.read("dsft.bin")), &frames, GameTitle::MM7);

    auto result = std::make_unique<ArenaTorch>();
    result->decoration = *decorations.decoration(id);
    result->sprites.open(files.read("data/sprites.lod"));
    for (size_t index = result->decoration.uSpriteID; ; ++index) {
        if (index >= frames.pSpriteSFrames.size())
            throw Exception("MM7's {} animation runs past its sprite frame table", arenaTorchName);
        SpriteFrame frame = frames.pSpriteSFrames[index];
        if (!(frame.flags & SPRITE_FRAME_IMAGE1) || !result->sprites.exists(frame.textureName))
            throw Exception("MM7's sprites.lod has no single image {} for {}", frame.textureName, arenaTorchName);
        if (index != result->decoration.uSpriteID && frame.paletteId != result->paletteId)
            throw Exception("MM7's {} frames name different palettes", arenaTorchName);
        result->paletteId = frame.paletteId;
        frame.textureName = std::string(arenaTorchSpritePrefix) + frame.textureName;
        result->frames.push_back(frame);
        if (!(frame.flags & SPRITE_FRAME_HAS_MORE))
            break;
    }
    result->decoration.uSpriteID = 0;

    const LodReader bitmaps(files.read("data/bitmaps.lod"));
    const std::string palette = fmt::format("pal{:03}", result->paletteId);
    if (!bitmaps.exists(palette))
        throw Exception("MM7's bitmaps.lod has no {}", palette);
    result->palette = lod::decodeImage(bitmaps.read(palette)).palette;
    return result;
}

void mm8::addArenaTorch(const ArenaTorch &torch, DecorationTable *decorations, SpriteFrameTable *frames) {
    if (decorations->decorationId(arenaTorchName) != DECORATION_NULL)
        return;
    DecorationData decoration = torch.decoration;
    decoration.uSpriteID = frames->pSpriteSFrames.size();
    frames->pSpriteSFrames.insert(frames->pSpriteSFrames.end(), torch.frames.begin(), torch.frames.end());
    const auto byName = [frames](uint16_t index, std::string_view name) {
        return ascii::noCaseLess(frames->pSpriteSFrames[index].spriteName, name);
    };
    const std::string_view name = torch.frames.front().spriteName;
    const auto position = std::lower_bound(frames->pSpriteEFrames.begin(), frames->pSpriteEFrames.end(), name, byName);
    frames->pSpriteEFrames.insert(position, static_cast<uint16_t>(decoration.uSpriteID));
    decorations->decorations.push_back(decoration);
}
