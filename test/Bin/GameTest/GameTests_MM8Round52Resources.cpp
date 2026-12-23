#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"

#include "GUI/UI/UIHouses.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/MediaPlayer.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"

static std::set<int> reachableSpriteFrames() {
    // Every frame of every sprite animation an MM8 consumer can ask for: decorations, objects with a sprite,
    // overlays, monsters and the two spell effects the engine looks up by name.
    std::set<int> starts;
    for (const DecorationData &decoration : pDecorationTable->decorations)
        starts.insert(decoration.uSpriteID);
    for (const ObjectData &object : pObjectTable->pObjects)
        if (!object.NoSprite())
            starts.insert(object.uSpriteID);
    for (const OverlayData &overlay : pOverlayTable->overlays)
        starts.insert(overlay.uSpriteFramesetID);
    for (const MonsterDesc &monster : pMonsterList->monsters)
        for (const std::string &name : monster.spriteNames)
            if (!name.empty())
                starts.insert(pSpriteFrameTable->FastFindSprite(name));
    for (std::string_view name : {"spell11", "spell84"})
        starts.insert(pSpriteFrameTable->FastFindSprite(name));

    std::set<int> result;
    for (int start : starts) {
        for (int frame = start; frame < std::ssize(pSpriteFrameTable->pSpriteSFrames); ++frame) {
            result.insert(frame);
            if (!(pSpriteFrameTable->pSpriteSFrames[frame].flags & SPRITE_FRAME_HAS_MORE))
                break;
        }
    }
    return result;
}

GAME_TEST(MM8ResourceProviders, ReachableSpritesResolve) {
    // The native sprite ledger excludes the eight optional Arena frames and their eight borrowed images.
    createClassProfileHero(game);
    const std::set<int> frames = reachableSpriteFrames();
    std::set<GraphicsImage *> images;
    std::vector<std::string> missing;
    for (int frame : frames) {
        SpriteFrame &data = pSpriteFrameTable->pSpriteSFrames[frame];
        if (data.textureName == "null")
            continue; // Blank, the renderer skips it.
        pSpriteFrameTable->InitializeSprite(frame);
        for (GraphicsImage *image : data.sprites) {
            if (image)
                images.insert(image);
            else
                missing.push_back(data.textureName);
        }
    }
    EXPECT_EQ(missing, std::vector<std::string>());
    const size_t borrowedTorchFrames = engine->resources()->hasMM8ArenaTorch() ? 8 : 0;
    EXPECT_EQ(frames.size(), 7367 + borrowedTorchFrames);
    EXPECT_EQ(images.size(), 8823 + borrowedTorchFrames);
}

GAME_TEST(MM8ResourceProviders, IconAnimationsAndItemPicturesResolve) {
    // The live item table adds three Arcomage ring pictures to the 620 native item rows with pictures.
    createClassProfileHero(game);
    std::vector<std::string> missing;
    for (std::string_view animation : {"spell21", "spell27", "sp109", "spell96", "turnhour", "turnstart", "turnstop"}) {
        const int id = pIconsFrameTable->animationId(animation);
        if (id < 0) {
            missing.emplace_back(animation);
            continue;
        }
        const int64_t length = pIconsFrameTable->animationLength(id).ticks();
        for (int64_t tick = 0; tick <= length; ++tick)
            if (pIconsFrameTable->animationFrame(id, Duration::fromTicks(tick))->size() == Sizei())
                missing.emplace_back(animation);
    }

    int pictures = 0;
    for (ItemId item : pItemTable->items.indices()) {
        const std::string &icon = pItemTable->items[item].iconName;
        if (icon.empty() || ascii::noCaseEquals(icon, "null"))
            continue;
        ++pictures;
        if (engine->resources()->iconSize(icon) == Sizei())
            missing.push_back(icon);
    }
    EXPECT_EQ(missing, std::vector<std::string>());
    EXPECT_EQ(pictures, 623);
}

GAME_TEST(MM8ResourceProviders, SoundIdsReachTheirSamples) {
    // Every named record of MM8's sound table reaches a sample in EnglishD.lod.
    createClassProfileHero(game);
    int named = 0;
    std::vector<std::string> missing;
    for (int id = 0; id < 37005; ++id) { // One past the highest sound id in dsounds.bin.
        const SoundInfo *info = pSoundList->soundInfo(static_cast<SoundId>(id));
        if (!info || info->name.empty() || ascii::noCaseEquals(info->name, "null"))
            continue;
        ++named;
        if (!pAudioPlayer->LoadSound(info->name))
            missing.push_back(info->name);
    }
    EXPECT_EQ(missing, std::vector<std::string>());
    EXPECT_EQ(named, 3437);
}

GAME_TEST(MM8ResourceProviders, HouseAndScriptMoviesResolve) {
    // Every house movie and every movie a script shows is in one of MM8's two movie archives, except the movies of
    // the Tribute Tomb and Balthazar Lair entrances, which MM8 doesn't ship and whose houses open without one.
    createClassProfileHero(game);
    std::set<int> housesWithoutMovie;
    for (HouseId house : houseTable.indices()) {
        if (houseTable[house].name.empty())
            continue;
        if (!pMediaPlayer->hasHouseMoviePayload(houseAnimation(houseTable[house].uAnimationID).video_name))
            housesWithoutMovie.insert(std::to_underlying(house));
    }
    EXPECT_EQ(housesWithoutMovie, std::set<int>({215, 499}));

    std::vector<std::string> scripts = {"global.evt"};
    for (const MapData &map : pMapTable->pInfos)
        if (!map.fileName.empty())
            scripts.push_back(map.fileName.substr(0, map.fileName.find('.')) + ".evt");
    int shown = 0;
    std::vector<std::string> missing;
    for (const std::string &script : scripts) {
        EvtProgram program = EvtProgram::load(engine->resources()->eventsData(script), GameTitle::MM8);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_ShowMovie)) {
            const std::string movie = trimRemoveQuotes(program.instruction(trigger.eventId, trigger.eventStep).str);
            ++shown;
            if (!pMediaPlayer->hasHouseMoviePayload(movie))
                missing.push_back(script + ": " + movie);
        }
    }
    EXPECT_EQ(missing, std::vector<std::string>());
    EXPECT_EQ(shown, 8);
}
