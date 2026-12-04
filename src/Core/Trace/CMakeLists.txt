cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(CORE_TRACE_SOURCES
        EventTrace.cpp)

set(CORE_TRACE_HEADERS
        EventTrace.h
        PaintEvent.h)

add_library(core_trace STATIC ${CORE_TRACE_SOURCES} ${CORE_TRACE_HEADERS})
target_check_style(core_trace)
target_link_libraries(core_trace PUBLIC
        core_serialization
        library_serialization
        library_json
        library_platform_interface
        library_config
        library_geometry)

if(OE_BUILD_TESTS)
    add_library(test_core_trace OBJECT Tests/EventTrace_ut.cpp)
    target_link_libraries(test_core_trace PUBLIC testing_unit core_trace library_platform_null)

    target_check_style(test_core_trace)

    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_core_trace)
endif()
