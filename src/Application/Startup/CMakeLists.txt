cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(APPLICATION_STARTUP_SOURCES
        GameStarter.cpp
        LogStarter.cpp
        FileSystemStarter.cpp)

set(APPLICATION_STARTUP_HEADERS
        GameTitleStartup.h
        GameStarter.h
        GameStarterOptions.h
        LogStarter.h
        FileSystemStarter.h)

add_library(application_startup_paths STATIC PathResolver.cpp PathResolver.h GameTitleStartup.h)
target_link_libraries(application_startup_paths PUBLIC library_environment_interface library_filesystem_native
        library_filesystem_lowercase library_logger utility)
target_check_style(application_startup_paths)

add_library(application_startup STATIC ${APPLICATION_STARTUP_SOURCES} ${APPLICATION_STARTUP_HEADERS})
target_check_style(application_startup)

target_link_libraries(application_startup
        PUBLIC
        application_startup_paths
        engine
        engine_components_control
        engine_components_diagnostics
        engine_components_deterministic
        engine_components_trace
        engine_graphics
        engine_graphics_renderer
        gui
        library_config
        library_fsm
        library_platform_null
        library_platform_implementation
        library_platform_application
        library_environment_implementation
        library_logger
        scripting
        utility)

if(OE_BUILD_TESTS)
    add_library(test_application_startup_paths OBJECT Tests/MM8Startup_ut.cpp)
    target_link_libraries(test_application_startup_paths PUBLIC testing_unit application_startup_paths)
    target_check_style(test_application_startup_paths)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_application_startup_paths)
endif()

