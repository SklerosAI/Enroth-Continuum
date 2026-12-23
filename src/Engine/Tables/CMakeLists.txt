cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_TABLES_SOURCES
        AutonoteTable.cpp
        AwardTable.cpp
        ChestTable.cpp
        DecorationTable.cpp
        HostilityTable.cpp
        HistoryTable.cpp
        HouseTable.cpp
        IconFrameTable.cpp
        ItemTable.cpp
        MapTable.cpp
        MM6ItemTable.cpp
        MM6PotionCombinations.cpp
        MerchantTable.cpp
        MessageScrollTable.cpp
        NPCTable.cpp
        ObjectTable.cpp
        OverlayTable.cpp
        PortraitFrameTable.cpp
        QuestTable.cpp
        ResourceMaskTable.cpp
        TextureFrameTable.cpp
        TileTable.cpp
        TransitionTable.cpp)

set(ENGINE_TABLES_HEADERS
        AutonoteTable.h
        AwardTable.h
        ChestTable.h
        DecorationTable.h
        HostilityTable.h
        HistoryTable.h
        HouseTable.h
        IconFrameTable.h
        ItemTable.h
        MapTable.h
        MM6PotionCombinations.h
        MerchantTable.h
        MessageScrollTable.h
        NPCTable.h
        ObjectTable.h
        OverlayTable.h
        PortraitFrameTable.h
        QuestTable.h
        ResourceMaskTable.h
        TextureFrameTable.h
        TileTable.h
        TransitionTable.h)

add_library(engine_tables STATIC ${ENGINE_TABLES_SOURCES} ${ENGINE_TABLES_HEADERS})
target_link_libraries(engine_tables PUBLIC engine_data library_lod)
target_check_style(engine_tables)

if(OE_BUILD_TESTS)
    add_library(test_engine_tables_mm6_awards OBJECT Tests/MM6AwardTable_ut.cpp)
    target_link_libraries(test_engine_tables_mm6_awards PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm6_awards)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm6_awards)

    add_library(test_engine_tables_arcomage_rows OBJECT Tests/ArcomageRingRows_ut.cpp)
    target_link_libraries(test_engine_tables_arcomage_rows PUBLIC testing_unit engine)
    target_check_style(test_engine_tables_arcomage_rows)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_arcomage_rows)

    add_library(test_engine_tables_mm6_house OBJECT Tests/MM6HouseType_ut.cpp)
    target_link_libraries(test_engine_tables_mm6_house PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm6_house)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm6_house)

    add_library(test_engine_tables_mm8_items OBJECT Tests/MM8ItemTable_ut.cpp)
    target_link_libraries(test_engine_tables_mm8_items PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm8_items)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm8_items)

    add_library(test_engine_tables_mm8_parser_safety OBJECT Tests/MM8CodexParserSafety_ut.cpp)
    target_link_libraries(test_engine_tables_mm8_parser_safety PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm8_parser_safety)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm8_parser_safety)

    add_library(test_engine_tables_mm8_map_types OBJECT Tests/MM8MapTypes_ut.cpp)
    target_link_libraries(test_engine_tables_mm8_map_types PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm8_map_types)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm8_map_types)

    add_library(test_engine_tables_mm8_localization OBJECT Tests/MM8LanguageResources_ut.cpp Tests/MM8Localization_ut.cpp)
    target_link_libraries(test_engine_tables_mm8_localization PUBLIC testing_unit engine)
    target_check_style(test_engine_tables_mm8_localization)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm8_localization)

    add_library(test_engine_tables_mm8_npc OBJECT Tests/MM8NpcTable_ut.cpp)
    target_link_libraries(test_engine_tables_mm8_npc PUBLIC testing_unit engine_tables)
    target_check_style(test_engine_tables_mm8_npc)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_mm8_npc)

    add_library(test_engine_tables_parser_safety OBJECT Tests/NativeTableParserSafety_ut.cpp)
    target_link_libraries(test_engine_tables_parser_safety PUBLIC testing_unit engine)
    target_check_style(test_engine_tables_parser_safety)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_tables_parser_safety)
endif()
