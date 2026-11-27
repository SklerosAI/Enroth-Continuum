#include "MapTable.h"

#include <cassert>
#include <array>
#include <map>
#include <string>
#include <utility>

#include "Library/Lod/LodReader.h"
#include "Library/Serialization/Serialization.h"

#include "Utility/Exception.h"
#include "Utility/MapAccess.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

MapTable *pMapTable;

void MapTable::Initialize(const Blob &mapStats, GameTitle gameTitle) {
    // mapstats.txt table structure: map id | name (localized) | file name | ... |
    //                               map designer (set only in mm6, not used) | dev notes | parent map (not used).
    static const std::map<std::string, uint8_t, ascii::NoCaseLess> eaxEnvMap = {
        {"GENERIC", 0},
        {"PADDEDCELL", 1},
        {"ROOM", 2},
        {"BATHROOM", 3},
        {"LIVINGROOM", 4},
        {"STONEROOM", 5},
        {"AUDITORIUM", 6},
        {"CONCERTHALL", 7},
        {"CAVE", 8},
        {"ARENA", 9},
        {"HANGAR", 10},
        {"CARPETEDHALLWAY", 11},
        {"HALLWAY", 12},
        {"STONECORRIDOR", 13},
        {"ALLEY", 14},
        {"FOREST", 15},
        {"CITY", 16},
        {"MOUNTAIN", 17},
        {"QUARRY", 18},
        {"PLAINS", 19},
        {"PARKINGLOT", 20},
        {"SEWERPIPE", 21},
        {"UNDERWATER", 22},
        {"DRUGGED", 23},
        {"DIZZY", 24},
        {"PSYCHOTIC", 25},
    };

    auto parseRange = [](std::string_view s, uint8_t *minOut, uint8_t *maxOut) {
        // Range cells can have leading whitespace (e.g. " 2-5"), so trim before each fromString.
        auto dash = s.find('-');
        if (dash == std::string_view::npos) {
            *minOut = fromString<int>(trim(s));
            *maxOut = *minOut;
        } else {
            *minOut = fromString<int>(trim(s.substr(0, dash)));
            *maxOut = fromString<int>(trim(s.substr(dash + 1)));
        }
    };

    for (std::string_view line : split(mapStats.str()).by("\r\n").drop(3).skip("")) {
        std::array<std::string_view, 30> tokens = split(line).by('\t');
        if ((gameTitle == GameTitle::MM6 || gameTitle == GameTitle::MM8) && trim(tokens[0]).empty())
            continue; // MM6 and MM8 have tab-filled trailing rows.
        MapId mapId = static_cast<MapId>(fromString<int>(tokens[0]));
        if (!pInfos.indices().contains(mapId))
            throw Exception("Map table map id {} is outside the supported range", std::to_underlying(mapId));
        if (gameTitle == GameTitle::MM8 && trim(tokens[2]).empty())
            continue; // MM8's rows after its 61 maps are unused slots with no map file.
        MapData &info = pInfos[mapId];
        info.name = unquote(tokens[1]);
        info.fileName = ascii::toLower(unquote(tokens[2]));
        info.numResets = fromString<int>(tokens[3]);
        info.firstVisitedAt = fromString<int>(tokens[4]);
        if (gameTitle == GameTitle::MM6) {
            info.respawnIntervalDays = fromString<int>(tokens[5]);
            info.disarmDifficulty = fromString<int>(tokens[6]);
            info.trapDamageD20DiceCount = fromString<int>(tokens[7]);
            info.mapTreasureLevel = static_cast<MapTreasureLevel>(fromString<int>(tokens[8]));
            info.encounterChance = fromString<int>(tokens[9]);
            info.encounter1Chance = fromString<int>(tokens[10]);
            info.encounter2Chance = fromString<int>(tokens[11]);
            info.encounter3Chance = fromString<int>(tokens[12]);
            // MM6 has an internal monster stem ("Mon Pic") followed by a
            // display label. Encounter spawning resolves the internal stem.
            info.encounter1MonsterInternalName = unquote(tokens[13]);
            info.Dif_M1 = fromString<int>(tokens[15]);
            parseRange(tokens[16], &info.encounter1MinCount, &info.encounter1MaxCount);
            info.encounter2MonsterInternalName = unquote(tokens[17]);
            info.Dif_M2 = fromString<int>(tokens[19]);
            parseRange(tokens[20], &info.encounter2MinCount, &info.encounter2MaxCount);
            info.encounter3MonsterInternalName = unquote(tokens[21]);
            info.Dif_M3 = fromString<int>(tokens[23]);
            parseRange(tokens[24], &info.encounter3MinCount, &info.encounter3MaxCount);
            info.musicId = static_cast<MusicId>(fromString<int>(tokens[25]));
            continue;
        }
        info.perceptionDifficulty = fromString<int>(tokens[5]);
        info.respawnIntervalDays = fromString<int>(tokens[6]);
        info.alertDays = fromString<int>(tokens[7]);
        info.baseStealingFine = fromString<int>(tokens[8]);
        info.disarmDifficulty = fromString<int>(tokens[9]);
        info.trapDamageD20DiceCount = fromString<int>(tokens[10]);
        info.mapTreasureLevel = static_cast<MapTreasureLevel>(fromString<int>(tokens[11]));
        info.encounterChance = fromString<int>(tokens[12]);
        info.encounter1Chance = fromString<int>(tokens[13]);
        info.encounter2Chance = fromString<int>(tokens[14]);
        info.encounter3Chance = fromString<int>(tokens[15]);
        info.encounter1MonsterInternalName = unquote(tokens[16]);
        info.Dif_M1 = fromString<int>(tokens[18]);
        parseRange(tokens[19], &info.encounter1MinCount, &info.encounter1MaxCount);
        info.encounter2MonsterInternalName = unquote(tokens[20]);
        info.Dif_M2 = fromString<int>(tokens[22]);
        parseRange(tokens[23], &info.encounter2MinCount, &info.encounter2MaxCount);
        info.encounter3MonsterInternalName = unquote(tokens[24]);
        info.Dif_M3 = fromString<int>(tokens[26]);
        parseRange(tokens[27], &info.encounter3MinCount, &info.encounter3MaxCount);
        info.musicId = static_cast<MusicId>(fromString<int>(tokens[28]));
        info.uEAXEnv = valueOr(eaxEnvMap, std::string(tokens[29]), 26);
    }
}

MapId MapTable::GetMapInfo(std::string_view fileName) {
    std::string mapName = ascii::toLower(fileName);

    for (MapId i : pInfos.indices()) {
        if (pInfos[i].fileName == mapName) {
            return i;
        }
    }

    assert(false); // TODO(captainurist): GUIWindow_IndoorEntryExit checks the result against MAP_INVALID, so this assert or that check is wrong.
    return MAP_INVALID;
}

MapId MapTable::GetMM6TransportMapInfo(const LodReader &gamesLod, size_t oneBasedDirectoryIndex) const {
    std::string fileName = ascii::toLower(gamesLod.entryNameAtDirectoryIndex(oneBasedDirectoryIndex));
    if (!fileName.ends_with(".blv") && !fileName.ends_with(".odm"))
        throw Exception("MM6 transport destination at Games LOD index {} is not a base map", oneBasedDirectoryIndex);

    for (MapId id : pInfos.indices()) {
        if (pInfos[id].fileName == fileName)
            return id;
    }

    throw Exception("MM6 transport destination at Games LOD index {} is absent from mapstats", oneBasedDirectoryIndex);
}
