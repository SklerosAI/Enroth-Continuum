cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

find_package(Threads REQUIRED)
add_library(library_diagnostics STATIC RollingDiagnosticWriter.cpp RollingDiagnosticWriter.h)
target_link_libraries(library_diagnostics PUBLIC library_json Threads::Threads)
target_check_style(library_diagnostics)

if(OE_BUILD_TESTS)
    add_library(test_library_diagnostics OBJECT Tests/RollingDiagnosticWriter_ut.cpp)
    target_link_libraries(test_library_diagnostics PUBLIC testing_unit library_diagnostics)
    target_check_style(test_library_diagnostics)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_library_diagnostics)
endif()
