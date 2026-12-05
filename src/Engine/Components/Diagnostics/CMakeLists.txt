cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

add_library(engine_components_diagnostics STATIC EngineDiagnosticRecorder.cpp EngineDiagnosticRecorder.h)
target_link_libraries(engine_components_diagnostics PUBLIC engine library_diagnostics library_logger
        library_platform_application library_platform_filters library_platform_proxy)
target_check_style(engine_components_diagnostics)

if(OE_BUILD_TESTS)
    add_library(test_engine_diagnostics OBJECT Tests/EngineDiagnosticRecorder_ut.cpp)
    target_link_libraries(test_engine_diagnostics PUBLIC testing_unit engine_components_diagnostics)
    target_check_style(test_engine_diagnostics)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_diagnostics)
endif()
