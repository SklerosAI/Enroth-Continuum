cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_SPELLS_SOURCES
        CastSpellInfo.cpp
        MM6SpellRules.cpp
        MM6FirstAidRules.cpp
        MM6PowerCureRules.cpp
        MM6TimedCureRules.cpp
        MM6CombatBuffRules.cpp
        MM8SharedSpells1.cpp
        MM8SharedSpells2.cpp
        MM8DragonSpells.cpp
        MM8RacialSpells.cpp
        MM8SpellCasts.cpp
        MM8SpellData.cpp
        MM8Cannon.cpp
        Spells.cpp)

set(ENGINE_SPELLS_HEADERS
        CastSpellInfo.h
        MM6SpellRules.h
        MM6FirstAidRules.h
        MM6PowerCureRules.h
        MM6TimedCureRules.h
        MM6CombatBuffRules.h
        MM8SharedSpells1.h
        MM8SharedSpells2.h
        MM8DragonSpells.h
        MM8RacialSpells.h
        MM8SpellCasts.h
        MM8SpellData.h
        MM8Cannon.h
        SpellBuff.h
        SpellEnums.h
        SpellEnumFunctions.h
        Spells.h)

add_library(engine_spells STATIC ${ENGINE_SPELLS_SOURCES} ${ENGINE_SPELLS_HEADERS})
target_link_libraries(engine_spells PUBLIC engine engine_mm8_executable)
target_check_style(engine_spells)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm6_spell_rules OBJECT Tests/MM6SpellRules_ut.cpp Tests/MM6FirstAidRules_ut.cpp
        Tests/MM6PowerCureRules_ut.cpp
        Tests/MM6TimedCureRules_ut.cpp Tests/MM6CombatBuffRules_ut.cpp
        Tests/MM6SpellDamageTag_ut.cpp)
    target_link_libraries(test_engine_mm6_spell_rules PUBLIC testing_unit engine_spells)
    target_check_style(test_engine_mm6_spell_rules)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm6_spell_rules)

    add_library(test_engine_mm8_spell_data OBJECT Tests/MM8SpellData_ut.cpp Tests/MM8RacialSpells_ut.cpp)
    target_link_libraries(test_engine_mm8_spell_data PUBLIC testing_unit engine_spells)
    target_check_style(test_engine_mm8_spell_data)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_spell_data)

    set(TEST_ENGINE_SPELLS_SOURCES Tests/Spells_ut.cpp)
    add_library(test_engine_spells OBJECT ${TEST_ENGINE_SPELLS_SOURCES})
    target_link_libraries(test_engine_spells PUBLIC testing_unit engine_spells)
    target_check_style(test_engine_spells)
    target_link_libraries(OpenEnroth_GameTest PUBLIC test_engine_spells)
endif()
