cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

add_library(engine_mm8_executable STATIC
    MM8Executable.cpp MM8Executable.h
    MM8ClassRules.cpp MM8ClassRules.h
    MM8SpellRules.cpp MM8SpellRules.h
    MM8Classes.h MM8Skills.h MM8Spells.h)
target_link_libraries(engine_mm8_executable PUBLIC engine_resources library_pe utility)
target_check_style(engine_mm8_executable)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_executable OBJECT Tests/MM8Executable_ut.cpp)
    target_link_libraries(test_engine_mm8_executable PUBLIC testing_unit engine_mm8_executable)
    target_check_style(test_engine_mm8_executable)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_executable)
endif()
