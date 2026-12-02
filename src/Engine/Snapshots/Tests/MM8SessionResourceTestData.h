#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"

inline Blob sessionResourceArchive(bool promotionMap = false, bool clericMap = false, bool trollMap = false, bool minotaurMap = false, bool vampireMap = false,
    bool dragonMaps = false, bool darkElfMaps = false) {
    Blob bytes;
    BlobOutputStream output(&bytes);
    LodWriter writer(&output, {LOD_VERSION_MM6_GAME, "synthetic resources", "maps"});
    writer.write("fixture.odm", Blob::fromString("payload is not decoded during resource construction"));
    if (promotionMap)
        writer.write("d16.blv", Blob::fromString("synthetic undecoded bound-map payload"));
    if (clericMap || darkElfMaps)
        writer.write("out07.odm", Blob::fromString("synthetic undecoded Cleric map payload"));
    if (trollMap)
        writer.write("out04.odm", Blob::fromString("synthetic undecoded Troll map payload"));
    if (minotaurMap)
        writer.write("d24.blv", Blob::fromString("synthetic undecoded Minotaur map payload"));
    if (vampireMap)
        writer.write("out06.odm", Blob::fromString("synthetic undecoded Vampire map payload"));
    if (darkElfMaps)
        writer.write("out03.odm", Blob::fromString("synthetic undecoded Dark Elf follow-up map payload"));
    if (dragonMaps) {
        writer.write("d17.blv", Blob::fromString("synthetic undecoded main Dragon map payload"));
        writer.write("d09.blv", Blob::fromString("synthetic undecoded relocated Dragon map payload"));
    }
    writer.close();
    output.close();
    return bytes;
}

struct SessionResourceFixture {
    Blob original;
    std::string archiveBytes = std::string(original.str());
    Blob borrowedArchive = Blob::view(archiveBytes);
    mm8::PortraitRules portraits{};
    ItemTable items{};
    MapTable maps;
    PortraitFrameTable portraitFrames;
    NPCStats npcs;
    OverlayTable overlays;
    MonsterStats stats;
    MonsterList monsters;
    ObjectTable objects;
    SpriteFrameTable spriteFrames;
    SpellStats spells;
    HostilityTable hostility{};

    explicit SessionResourceFixture(bool promotionMap = false, bool clericMap = false, bool trollMap = false, bool minotaurMap = false, bool vampireMap = false,
        bool dragonMaps = false, bool darkElfMaps = false) :
        original(sessionResourceArchive(promotionMap, clericMap, trollMap, minotaurMap, vampireMap, dragonMaps, darkElfMaps)) {
        for (ItemId id : items.items.indices()) {
            items.items[id].type = ITEM_TYPE_RING;
            items.itemSizes[id] = Sizei(1, 1);
        }
        portraits.stems[0] = "fixture-portrait";
        maps.pInfos[static_cast<MapId>(1)].fileName = "fixture.odm";
        if (promotionMap)
            maps.pInfos[static_cast<MapId>(27)].fileName = "D16.BLV"; // Selected canonicalization is case-insensitive.
        if (clericMap || darkElfMaps)
            maps.pInfos[static_cast<MapId>(7)].fileName = "Out07.odm";
        if (trollMap)
            maps.pInfos[static_cast<MapId>(4)].fileName = "Out04.odm";
        if (minotaurMap)
            maps.pInfos[static_cast<MapId>(35)].fileName = "D24.blv";
        if (vampireMap)
            maps.pInfos[static_cast<MapId>(6)].fileName = "Out06.odm";
        if (darkElfMaps)
            maps.pInfos[static_cast<MapId>(3)].fileName = "Out03.odm";
        if (dragonMaps) {
            maps.pInfos[static_cast<MapId>(28)].fileName = "D17.blv";
            maps.pInfos[static_cast<MapId>(20)].fileName = "D09.blv";
        }
        portraitFrames.pFrames.resize(25);
        for (auto &frame : portraitFrames.pFrames)
            frame.textureIndex = 1;
        const std::array talk = {PORTRAIT_TALK, PORTRAIT_MOUTH_OPEN_WIDE, PORTRAIT_MOUTH_OPEN_A, PORTRAIT_MOUTH_OPEN_O};
        for (size_t index = 0; index < talk.size(); ++index) {
            auto &frame = portraitFrames.pFrames[21 + index];
            frame.portrait = talk[index];
            frame.frameLength = 64_ticks;
            frame.animationLength = 64_ticks;
        }
        npcs.uNumNewNPCs = MM8NpcBacking::npcCount;
        npcs.pOriginalNPCData.resize(MM8NpcBacking::npcCount);
        npcs.pOriginalNPCData[550].name = "canonical fixture";
        npcs.pNPCData = npcs.pOriginalNPCData;
        overlays.overlays.resize(1);
        objects.pObjects.resize(1);
        spriteFrames.pSpriteSFrames.resize(1);
        stats.infos[static_cast<MonsterId>(1)].name = "populated fixture";
        monsters.monsters[static_cast<MonsterId>(1)].internalMonsterName = "fixture";
    }

    MM8SessionResourceInputs inputs(MM8NpcDomains extra = {}) const {
        return {borrowedArchive, portraits, items, maps, portraitFrames, npcs, overlays, stats, monsters, objects,
                spriteFrames, spells, hostility, std::move(extra)};
    }
};
