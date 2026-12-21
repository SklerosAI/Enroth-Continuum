#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Tables/TransitionTable.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Snapshots/TableSerialization.h"

#include "Media/Audio/SoundList.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

template<class Record, size_t N>
static Blob makeTable(const std::array<Record, N> &records) {
    std::string data(4 + sizeof(records), '\0');
    const uint32_t count = N;
    std::memcpy(data.data(), &count, 4);
    std::memcpy(data.data() + 4, records.data(), sizeof(records));
    return Blob::fromString(std::move(data));
}

UNIT_TEST(MM8Tables, MonsterNamesUseSixtyFourBytes) {
    // MM8 monster descriptors widen the internal name to 64 bytes and number monsters from 1.
    std::array<MonsterDesc_MM8, 198> records{};
    std::string longName = "A monster name longer than thirty-one characters";
    std::memcpy(records.front().internalMonsterName.data(), longName.data(), longName.size());
    records.back().monsterHeight = 198;

    MonsterList list;
    deserialize(makeTable(records), &list, GameTitle::MM8);
    EXPECT_EQ(list.monsters[static_cast<MonsterId>(1)].internalMonsterName, longName);
    EXPECT_EQ(list.monsters[static_cast<MonsterId>(198)].monsterHeight, 198);

    std::array<MonsterDesc_MM8, 197> truncated{};
    EXPECT_THROW(deserialize(makeTable(truncated), &list, GameTitle::MM8), Exception);
}

UNIT_TEST(MM8Tables, SoundIdZeroKeepsTheFirstRecord) {
    // Several MM8 sound records share id 0. The first one, the "null" entry, keeps it.
    std::array<SoundInfo_MM8, 3> records{};
    std::memcpy(records[0].name.data(), "null", 4);
    std::memcpy(records[1].name.data(), "01Female_Wince", 14);
    std::memcpy(records[2].name.data(), "fountain", 8);
    records[2].soundId = 10;

    SoundList list;
    deserialize(makeTable(records), &list, GameTitle::MM8);
    EXPECT_EQ(list.soundInfo(static_cast<SoundId>(0))->name, "null");
    EXPECT_EQ(list.soundInfo(static_cast<SoundId>(10))->name, "fountain");
}

UNIT_TEST(MM8Tables, OwnedBinaryTablesLoad) {
    // Every binary table of the owner's MM8 loads through the parser the engine picks for MM8.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    MonsterList monsters;
    deserialize(data->textData("dmonlist.bin"), &monsters, GameTitle::MM8);
    for (int id = 1; id <= 198; id++)
        EXPECT_FALSE(monsters.monsters[static_cast<MonsterId>(id)].internalMonsterName.empty()) << id;

    SoundList sounds;
    deserialize(data->textData("dsounds.bin"), &sounds, GameTitle::MM8);
    EXPECT_EQ(sounds.soundInfo(static_cast<SoundId>(0))->name, "null");

    for (const char *name : {"dtile.bin", "dtile2.bin", "dtile3.bin"}) {
        TileTable tiles;
        EXPECT_NO_THROW(deserialize(data->textData(name), &tiles, GameTitle::MM8)) << name;
    }
    DecorationTable decorations;
    EXPECT_NO_THROW(deserialize(data->textData("ddeclist.bin"), &decorations, GameTitle::MM8));
    ObjectTable objects;
    EXPECT_NO_THROW(deserialize(data->textData("dobjlist.bin"), &objects, GameTitle::MM8));
    SpriteFrameTable sprites;
    EXPECT_NO_THROW(deserialize(data->textData("dsft.bin"), &sprites, GameTitle::MM8));
    IconFrameTable icons;
    EXPECT_NO_THROW(deserialize(data->textData("dift.bin"), &icons));
    TextureFrameTable textures;
    EXPECT_NO_THROW(deserialize(data->textData("dtft.bin"), &textures));
    PortraitFrameTable portraits;
    EXPECT_NO_THROW(deserialize(data->textData("dpft.bin"), &portraits));
    OverlayTable overlays;
    EXPECT_NO_THROW(deserialize(data->textData("doverlay.bin"), &overlays));
}

UNIT_TEST(MM8Tables, OwnedTextTablesSkipBlankRows) {
    // MM8's map, transition and autonote tables have tab-filled and unused rows and number past MM7's highest rows.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    MapTable maps;
    ASSERT_NO_THROW(maps.Initialize(data->textData("mapstats.txt"), GameTitle::MM8));
    int mapCount = 0;
    for (const MapData &map : maps.pInfos)
        mapCount += !map.fileName.empty();
    EXPECT_EQ(mapCount, 61); // One per MM8 map file in games.lod.

    ASSERT_NO_THROW(initializeTransitions(data->textData("trans.txt")));
    EXPECT_FALSE(pTransitionStrings[500].empty());

    ASSERT_NO_THROW(initializeAutonotes(data->textData("autonote.txt")));
    EXPECT_FALSE(pAutonoteTxt[295].pText.empty());
}

namespace {
// Declared table fixture: real MM8 parser entry, independent columns and both native attack/spell slots.
std::string monsterParserTable(std::string_view firstSpell, std::string_view secondSpell,
                               std::string_view firstAttack = "Phys", std::string_view secondAttack = "Phys") {
    std::array<std::string_view, 39> cells;
    cells.fill("0");
    cells[0] = "1";
    cells[1] = "Parser witness";
    cells[2] = "Parser witness";
    cells[3] = "1";
    cells[4] = "10";
    cells[9] = "N";
    cells[10] = "Short";
    cells[11] = "Normal";
    cells[17] = firstAttack;
    cells[18] = "1D1";
    cells[20] = "50";
    cells[21] = secondAttack;
    cells[22] = "1D1";
    cells[24] = "50";
    cells[25] = firstSpell;
    cells[26] = "50";
    cells[27] = secondSpell;
    std::string result = "header\r\nheader\r\nheader\r\nheader\r\n";
    for (size_t index = 0; index < cells.size(); ++index) {
        if (index)
            result += '\t';
        result += cells[index];
    }
    return result + "\r\n";
}
} // namespace

UNIT_TEST(MM8Tables, BothSpellColumnsAcceptNativeGrandmasterGMAndLegacyGWithoutChangingRank) {
    MonsterStats stats;
    stats.Initialize(Blob::fromString(monsterParserTable("Ice Bolt,GM,12", "Ice Blast,G,17")), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE);
    const auto &row = stats.infos[static_cast<MonsterId>(1)];
    EXPECT_EQ(row.spell1SkillMastery, CombinedSkillValue(12, MASTERY_GRANDMASTER));
    EXPECT_EQ(row.spell2SkillMastery, CombinedSkillValue(17, MASTERY_GRANDMASTER));
    stats.Initialize(Blob::fromString(monsterParserTable("Ice Bolt,G,12", "Ice Blast,GM,17")), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE);
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(1)].spell1SkillMastery, CombinedSkillValue(12, MASTERY_GRANDMASTER));
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(1)].spell2SkillMastery, CombinedSkillValue(17, MASTERY_GRANDMASTER));
}

UNIT_TEST(MM8Tables, BothSpellColumnsKeepIceBoltDistinctFromIceBlast) {
    MonsterStats stats;
    for (bool swapped : {false, true}) {
        stats.Initialize(Blob::fromString(monsterParserTable(swapped ? "Ice Blast,M,8" : "Ice Bolt,M,8",
                                                           swapped ? "Ice Bolt,M,8" : "Ice Blast,M,8")), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE);
        const auto &row = stats.infos[static_cast<MonsterId>(1)];
        EXPECT_EQ(row.spell1Id, swapped ? SPELL_WATER_ICE_BLAST : SPELL_WATER_ICE_BOLT);
        EXPECT_EQ(row.spell2Id, swapped ? SPELL_WATER_ICE_BOLT : SPELL_WATER_ICE_BLAST);
        EXPECT_EQ(row.spell1SkillMastery, CombinedSkillValue(8, MASTERY_MASTER));
        EXPECT_EQ(row.spell2SkillMastery, CombinedSkillValue(8, MASTERY_MASTER));
    }
}

UNIT_TEST(MM8Tables, BothAttackColumnsKeepEnergyDistinctFromEarth) {
    MonsterStats stats;
    for (bool swapped : {false, true}) {
        stats.Initialize(Blob::fromString(monsterParserTable("0", "0", swapped ? "Earth" : "Ener",
                                                           swapped ? "Ener" : "Earth")), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE);
        const auto &row = stats.infos[static_cast<MonsterId>(1)];
        EXPECT_EQ(row.attack1Type, swapped ? DAMAGE_EARTH : DAMAGE_ENERGY);
        EXPECT_EQ(row.attack2Type, swapped ? DAMAGE_ENERGY : DAMAGE_EARTH);
    }
}

UNIT_TEST(MM8Tables, BothAttackColumnsKeepBodyDistinctFromPhysical) {
    MonsterStats stats;
    for (bool swapped : {false, true}) {
        stats.Initialize(Blob::fromString(monsterParserTable("0", "0", swapped ? "Phys" : "Body",
                                                           swapped ? "Body" : "Phys")), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE);
        const auto &row = stats.infos[static_cast<MonsterId>(1)];
        EXPECT_EQ(row.attack1Type, swapped ? DAMAGE_PHYSICAL : DAMAGE_BODY);
        EXPECT_EQ(row.attack2Type, swapped ? DAMAGE_BODY : DAMAGE_PHYSICAL);
    }
}

UNIT_TEST(MM8Tables, OwnedMonsterTableLoads) {
    // MM8's monsters.txt writes grandmaster as "GM", has its own spell names and blank rows after its 198 monsters.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    MonsterStats stats;
    ASSERT_NO_THROW(stats.Initialize(data->textData("monsters.txt"), GameTitle::MM8, MONSTER_MISSILE_NAMES_GRAYFACE));
    EXPECT_FALSE(stats.infos[static_cast<MonsterId>(198)].name.empty());
    EXPECT_TRUE(stats.infos[static_cast<MonsterId>(199)].name.empty());
    EXPECT_TRUE(stats.infos[static_cast<MonsterId>(103)].flying); // Its fly cell is "0", which isn't "n".
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(18)].spell1Id, SPELL_FIRE_FIRE_BOLT); // Spelled "Firebolt".
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(47)].spell1Id, SPELL_LIGHT_DAY_OF_PROTECTION); // Written "Day of the Gods".
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(75)].spell1SkillMastery.mastery(), MASTERY_GRANDMASTER); // Written "GM".
    EXPECT_EQ(stats.infos[static_cast<MonsterId>(145)].spell1Id, SPELL_LIGHT_PARALYZE);

    ASSERT_NO_THROW(stats.InitializePlacements(data->textData("placemon.txt")));
    EXPECT_FALSE(stats.uniqueNames[130].empty()); // MM7's placemon.txt stops at 30.
}

UNIT_TEST(MM8Tables, OwnedMonsterMissileNames) {
    // Boulders and Skeleton Bowmen shot nothing, MM8-Rel.exe doesn't read their Rock and FireAr missiles.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    for (MonsterMissileNames names : {MONSTER_MISSILE_NAMES_GRAYFACE, MONSTER_MISSILE_NAMES_VANILLA}) {
        SCOPED_TRACE(std::to_underlying(names));
        bool grayFace = names == MONSTER_MISSILE_NAMES_GRAYFACE;
        MonsterStats stats;
        stats.Initialize(data->textData("monsters.txt"), GameTitle::MM8, names);
        const MonsterInfo &boulder = stats.infos[static_cast<MonsterId>(142)];
        const MonsterInfo &bowman = stats.infos[static_cast<MonsterId>(172)];
        EXPECT_EQ(boulder.attack2MissileType, grayFace ? MONSTER_PROJECTILE_EARTH_BOLT : MONSTER_PROJECTILE_NONE);
        EXPECT_EQ(bowman.attack2MissileType, grayFace ? MONSTER_PROJECTILE_FLAMING_ARROW : MONSTER_PROJECTILE_NONE);
        EXPECT_EQ(bowman.attack1MissileType, MONSTER_PROJECTILE_ARROW);
        EXPECT_EQ(stats.infos[static_cast<MonsterId>(13)].attack2MissileType, MONSTER_PROJECTILE_FLAMING_ARROW); // Written "ArrowF".
    }
}

UNIT_TEST(MM8Tables, OwnedHostilityTableLoads) {
    // MM8's hostile.txt covers 67 monster types and pads with empty cells.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    HostilityTable table;
    ASSERT_NO_THROW(table.Initialize(data->textData("hostile.txt")));
    EXPECT_EQ(table.relations[static_cast<MonsterType>(3)][MONSTER_TYPE_INVALID], HOSTILITY_LONG); // The party row.
    EXPECT_EQ(table.relations[static_cast<MonsterType>(70)][MONSTER_TYPE_INVALID], HOSTILITY_FRIENDLY); // Past MM8's types.
}

UNIT_TEST(MM8Tables, OwnedHouseTableLoads) {
    // MM8's 2devents.txt adds spell shops and the inn, and leaves a space in some hour cells.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ASSERT_NO_THROW(initializeHouses(data->textData("2devents.txt"), GameTitle::MM8));
    int inns = 0;
    for (const HouseData &house : houseTable)
        inns += house.uType == HOUSE_TYPE_ADVENTURERS_INN;
    EXPECT_EQ(inns, 5);
}

UNIT_TEST(MM8Tables, HouseTypesFollowTheExe) {
    // MM8 typed Spell Shops apart from the Elemental Guild and Castle Entrances as Mercenary Guilds, where MM8-Rel.exe types them 14 and 0.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ASSERT_NO_THROW(initializeHouses(data->textData("2devents.txt"), GameTitle::MM8));
    int elementalGuilds = 0;
    int mercenaryGuilds = 0;
    for (const HouseData &house : houseTable) {
        elementalGuilds += house.uType == HOUSE_TYPE_ELEMENTAL_GUILD;
        mercenaryGuilds += house.uType == HOUSE_TYPE_MERCENARY_GUILD;
    }
    EXPECT_EQ(elementalGuilds, 29); // Four Elemental Guilds and 25 Spell Shops.
    EXPECT_EQ(mercenaryGuilds, 0);
    EXPECT_EQ(houseTable[static_cast<HouseId>(144)].uType, HOUSE_TYPE_ELEMENTAL_GUILD); // A Spell Shop.
    EXPECT_EQ(houseTable[static_cast<HouseId>(173)].uType, HOUSE_TYPE_INVALID); // Clan Leader's Hall, a Castle Entrance.
}

UNIT_TEST(MM8Tables, SpellNumbersTranslate) {
    // MM8 reorders three Mind spells, replaces two MM7 spells and numbers its racial schools from 100.
    EXPECT_EQ(mm8::engineSpell(2), SPELL_FIRE_FIRE_BOLT);
    EXPECT_EQ(mm8::engineSpell(56), SPELL_MIND_TELEPATHY);
    EXPECT_EQ(mm8::engineSpell(59), SPELL_MIND_MIND_BLAST);
    EXPECT_EQ(mm8::engineSpell(82), SPELL_LIGHT_SUMMON_WISP);
    EXPECT_EQ(mm8::engineSpell(96), SPELL_DARK_DARK_GRASP);
    EXPECT_EQ(mm8::engineSpell(100), SPELL_DARK_ELF_GLAMOUR);
    EXPECT_EQ(mm8::engineSpell(103), SPELL_DARK_ELF_DARKFIRE_BOLT);
    EXPECT_EQ(mm8::engineSpell(104), std::nullopt);
    EXPECT_EQ(mm8::engineSpell(111), SPELL_VAMPIRE_LIFEDRAIN);
    EXPECT_EQ(mm8::engineSpell(125), SPELL_DRAGON_WING_BUFFET);
    EXPECT_EQ(mm8::engineSpell(132), std::nullopt);
}

UNIT_TEST(MM8Tables, OwnedSpellTableLoads) {
    // MM8's spells.txt numbers spells to 132, which the loader wrote past MM7's 99 spells.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    SpellStats stats;
    ASSERT_NO_THROW(stats.Initialize(data->textData("spells.txt"), GameTitle::MM8));
    EXPECT_EQ(stats.pInfos[SPELL_MIND_TELEPATHY].name, "Telepathy");
    EXPECT_EQ(stats.pInfos[SPELL_DARK_DARK_GRASP].name, "Dark Grasp");
    EXPECT_EQ(stats.pInfos[SPELL_DRAGON_WING_BUFFET].name, "Wing Buffet");
    EXPECT_EQ(stats.pInfos[SPELL_BOW_ARROW].name, "");
}

UNIT_TEST(MM8Tables, ClassAndSkillNumbersTranslate) {
    // MM8's classes and skills translate into engine values and back, and MM8's own ones sit past MM7's ranges.
    for (int native = 0; native < 16; native++) {
        std::optional<Class> engine = mm8::engineClass(native);
        ASSERT_TRUE(engine) << native;
        EXPECT_GT(*engine, CLASS_LAST);
        EXPECT_EQ(mm8::nativeClass(*engine), native);
    }
    EXPECT_EQ(mm8::engineClass(14), CLASS_MM8_DRAGON);
    EXPECT_EQ(mm8::engineClass(16), std::nullopt);
    EXPECT_EQ(mm8::nativeClass(CLASS_KNIGHT), std::nullopt);

    for (int native = 0; native < 39; native++) {
        std::optional<Skill> engine = mm8::engineSkill(native);
        ASSERT_TRUE(engine) << native;
        EXPECT_EQ(mm8::nativeSkill(*engine), native);
    }
    EXPECT_EQ(mm8::engineSkill(21), SKILL_DARK_ELF_ABILITY);
    EXPECT_EQ(mm8::engineSkill(26), SKILL_REPAIR);
    EXPECT_EQ(mm8::engineSkill(30), SKILL_REGENERATION);
    EXPECT_EQ(mm8::engineSkill(31), SKILL_TRAP_DISARM);
    EXPECT_EQ(mm8::nativeSkill(SKILL_DIPLOMACY), std::nullopt);
    EXPECT_GT(SKILL_FIRST_MM8, SKILL_LAST);
}
