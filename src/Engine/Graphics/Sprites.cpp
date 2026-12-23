#include "Engine/Graphics/Sprites.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <string>
#include <string_view>

#include "Engine/AssetsManager.h"
#include "Engine/Data/DecorationData.h"
#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Seasons.h"

#include "Library/Logger/Logger.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

SpriteFrameTable *pSpriteFrameTable;

//----- (0044D4F6) --------------------------------------------------------
void SpriteFrameTable::resetLoadedSprites() {
    for (SpriteFrame &spriteFrame : pSpriteSFrames) {
        spriteFrame.flags &= ~SPRITE_FRAME_LOADED;
        spriteFrame.sprites.fill(nullptr);
    }
}

std::string SpriteFrame::imageName(SpriteFrameFlags layoutFlags, int octant, GameTitle title, ResourceManager *resources) const {
    if (layoutFlags & SPRITE_FRAME_IMAGE1)
        return textureName;
    if (layoutFlags & SPRITE_FRAME_IMAGES3) {
        constexpr std::array<int, 8> views = {0, 0, 2, 4, 4, 4, 2, 0};
        return fmt::format("{}{}", textureName, views[octant]);
    }
    if (layoutFlags & SPRITE_FRAME_FIDGET) {
        if (octant >= 3 && octant <= 5)
            return fmt::format("{}stA{}", std::string_view(textureName).substr(0, textureName.size() - 3), octant == 4 ? 4 : 3);
        constexpr std::array<int, 8> views = {0, 1, 2, 0, 0, 0, 2, 1};
        return fmt::format("{}{}", textureName, views[octant]);
    }
    if (octant > 0 && (flags & mirrorFlagForOctant(octant)))
        return fmt::format("{}{}", textureName, 8 - octant);

    if (textureName.size() < 7 || (title == GameTitle::MM6 && textureName.size() == 7) ||
        (title == GameTitle::MM8 && !resources->hasSprite(textureName)))
        return fmt::format("{}{}", textureName, octant);
    return textureName;
}

//----- (0044D513) --------------------------------------------------------
void SpriteFrameTable::InitializeSprite(signed int uSpriteID) {
    if (uSpriteID < 0 || uSpriteID >= std::ssize(pSpriteSFrames))
        return;

    const SpriteFrameFlags layout = pSpriteSFrames[uSpriteID].flags;
    if (layout & SPRITE_FRAME_LOADED)
        return;
    pSpriteSFrames[uSpriteID].flags |= SPRITE_FRAME_LOADED;

    const GameTitle title = engine->gameTitle();
    ResourceManager *resources = engine->resources();
    for (int index = uSpriteID; ; ++index) {
        SpriteFrame &frame = pSpriteSFrames[index];
        if (layout & SPRITE_FRAME_IMAGE1) {
            const std::string name = frame.imageName(layout, 0, title, resources);
            GraphicsImage *sprite = assets->getSprite(name);
            if (!sprite)
                MM_WARNING("Sprite {} not loaded!", name);
            frame.sprites.fill(sprite);
        } else {
            const bool directional = !(layout & (SPRITE_FRAME_IMAGES3 | SPRITE_FRAME_FIDGET));
            for (int octant = 0; octant < 8; ++octant) {
                const std::string name = frame.imageName(layout, octant, title, resources);
                const bool blank = directional && ((title == GameTitle::MM6 && !resources->hasSprite(name)) ||
                                                    (title == GameTitle::MM8 && frame.textureName == "null"));
                GraphicsImage *sprite = blank ? nullptr : assets->getSprite(name);
                assert(sprite || blank);
                frame.sprites[octant] = sprite;
            }
        }

        if (!(frame.flags & SPRITE_FRAME_HAS_MORE))
            break;
    }
}

//----- (0044D813) --------------------------------------------------------
int SpriteFrameTable::FastFindSprite(std::string_view pSpriteName) {
    auto cmp = [this] (uint16_t index, std::string_view name) {
        return ascii::noCaseLess(pSpriteSFrames[index].spriteName, name);
    };

    auto pos = std::lower_bound(pSpriteEFrames.begin(), pSpriteEFrames.end(), pSpriteName, cmp);
    if (pos == pSpriteEFrames.end())
        return 0;

    return ascii::noCaseEquals(pSpriteSFrames[*pos].spriteName, pSpriteName) ? *pos : 0;
}

//----- (0044D8D0) --------------------------------------------------------
SpriteFrame *SpriteFrameTable::GetFrame(int uSpriteID, Duration uTime) {
    InitializeSprite(uSpriteID);
    SpriteFrame *first = &pSpriteSFrames[uSpriteID];
    SpriteFrame *v4 = first;
    if (!(v4->flags & SPRITE_FRAME_HAS_MORE) || !v4->animationLength)
        return v4;

    // uAnimLength / uAnimTime = actual number of frames in sprite
    for (Duration t = uTime % v4->animationLength; t >= v4->frameLength && (v4->flags & SPRITE_FRAME_HAS_MORE); ++v4)
        t -= v4->frameLength;

    // TODO(pskelton): investigate and fix properly - dragon breath is missing last two frames??
    // quick fix so it doesnt return empty sprite
    while (v4 != first && v4->sprites[0] == nullptr)
        --v4;

    return v4;
}

//----- (0044D91F) --------------------------------------------------------
SpriteFrame *SpriteFrameTable::GetFrameReversed(int uSpriteID, Duration time) {
    InitializeSprite(uSpriteID);
    SpriteFrame *sprite = &pSpriteSFrames[uSpriteID];
    if (!(sprite->flags & SPRITE_FRAME_HAS_MORE) || !sprite->animationLength)
        return sprite;

    for (Duration t = sprite->animationLength - time % sprite->animationLength; t >= sprite->frameLength && (sprite->flags & SPRITE_FRAME_HAS_MORE); ++sprite)
        t -= sprite->frameLength;

    return sprite;
}

SpriteFrame *LevelDecorationChangeSeason(const DecorationData *desc, Duration t, int month) {
    int spriteId = spriteIdForSeason(desc->uSpriteID, month);
    return pSpriteFrameTable->GetFrame(spriteId, t);
}
