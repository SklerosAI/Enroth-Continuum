cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

set(BIN_OPENENROTH_SOURCES
        OpenEnroth.cpp
        OpenEnrothOptions.cpp)

set(BIN_OPENENROTH_HEADERS
        OpenEnrothOptions.h)

if(OE_BUILD_PLATFORM STREQUAL "android")
    add_library(main SHARED)
    target_sources(main PUBLIC ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})
    target_check_style(main)
    target_link_libraries(main PUBLIC application library_cli library_platform_main library_stack_trace)
    target_link_options(main PRIVATE "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/libmain.map")
else()
    if (WIN32)
        add_executable(OpenEnroth ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/OpenEnroth.rc)

        install(TARGETS OpenEnroth)
    elseif(APPLE)
        # Set apple plist items and icon
        set(MACOSX_BUNDLE_BUNDLE_NAME "OpenEnroth")
        set(MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
        set(MACOSX_BUNDLE_COPYRIGHT "GPLv3")
        set(MACOSX_BUNDLE_GUI_IDENTIFIER "OpenEnroth")
        set(MACOSX_BUNDLE_ICON_FILE "OpenEnroth")  # Legacy .icns for pre-Tahoe macOS
        set(MACOSX_BUNDLE_INFO_STRING "Open reimplementation of Might and Magic 6 7 8 game engine.")
        set(MACOSX_BUNDLE_LONG_VERSION_STRING "${PROJECT_VERSION}")
        set(MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

        # Legacy .icns icon (for macOS < 26)
        set(OpenEnroth_ICON ${CMAKE_CURRENT_SOURCE_DIR}/OpenEnroth.icns)
        set_source_files_properties(${OpenEnroth_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

        # Assets.car for macOS 26+ (Tahoe)
        set(OpenEnroth_ASSETS_CAR ${CMAKE_CURRENT_SOURCE_DIR}/Assets.car)
        set_source_files_properties(${OpenEnroth_ASSETS_CAR} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

        # Preserve the upstream catalog selection for the general and MM6 apps.
        # Leave CMake's ${MACOSX_BUNDLE_*} placeholders for per-target generation.
        set(EC_BUNDLE_ICON_NAME_ENTRY "\t<key>CFBundleIconName</key>\n\t<string>OpenEnroth</string>")
        configure_file(Info.plist.in OpenEnrothInfo.plist.in @ONLY)

        add_executable(OpenEnroth MACOSX_BUNDLE ${OpenEnroth_ICON} ${OpenEnroth_ASSETS_CAR} ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})
        set_target_properties(OpenEnroth PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/OpenEnrothInfo.plist.in)

        # Atlas packages the playable MM7 runtime in its own immutable helper
        # slot. Keep the general OpenEnroth binary available for development.
        # MM7 uses the tracked Atlas artwork on every macOS version. Omit the
        # catalog name and upstream Assets.car so Tahoe also selects this .icns.
        set(MM7_ICON ${PROJECT_SOURCE_DIR}/launcher/AtlasIcon.icns)
        set_source_files_properties(${MM7_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        set(EC_BUNDLE_ICON_NAME_ENTRY "")
        configure_file(Info.plist.in MM7Info.plist.in @ONLY)
        add_executable(MM7 MACOSX_BUNDLE ${MM7_ICON} ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})
        set_target_properties(MM7 PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/MM7Info.plist.in
            MACOSX_BUNDLE_ICON_FILE "AtlasIcon"
            MACOSX_BUNDLE_BUNDLE_NAME "Enroth Continuum MM7"
            MACOSX_BUNDLE_BUNDLE_VERSION "0.3.2"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "0.3.2"
            MACOSX_BUNDLE_LONG_VERSION_STRING "Enroth Continuum MM7 0.3.2"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.sklerosai.enrothcontinuum.mm7"
            MACOSX_BUNDLE_INFO_STRING "Personal Might and Magic VII runtime based on OpenEnroth."
            MACOSX_BUNDLE_COPYRIGHT "OpenEnroth and Enroth Continuum contributors (LGPL-3.0-or-later)")
        target_compile_definitions(MM7 PRIVATE EC_MM7_ONLY=1)
        target_link_libraries(MM7 PUBLIC application library_cli library_platform_main library_stack_trace)
        target_check_style(MM7)
        # Resource removal is also needed when an existing MM7.app is rebuilt.
        add_custom_command(TARGET MM7 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E rm -f
                "$<TARGET_BUNDLE_DIR:MM7>/Contents/Resources/Assets.car"
                "$<TARGET_BUNDLE_DIR:MM7>/Contents/Resources/OpenEnroth.icns"
            VERBATIM)

        # The personal MM6 runtime is an independent sibling app. It never
        # selects MM7 data or profile paths, and the Atlas only stages it after
        # the separate MM6 play/save gate passes.
        add_executable(MM6 MACOSX_BUNDLE ${OpenEnroth_ICON} ${OpenEnroth_ASSETS_CAR} ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})
        set_target_properties(MM6 PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/OpenEnrothInfo.plist.in
            MACOSX_BUNDLE_BUNDLE_NAME "Might and Magic VI"
            MACOSX_BUNDLE_BUNDLE_VERSION "0.3.2"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "0.3.2"
            MACOSX_BUNDLE_LONG_VERSION_STRING "Enroth Continuum MM6 0.3.2"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.sklerosai.enrothcontinuum.mm6"
            MACOSX_BUNDLE_INFO_STRING "Personal Might and Magic VI runtime based on OpenEnroth."
            MACOSX_BUNDLE_COPYRIGHT "OpenEnroth and Enroth Continuum contributors (LGPLv3)")
        target_compile_definitions(MM6 PRIVATE EC_MM6_ONLY=1)
        target_link_libraries(MM6 PUBLIC application library_cli library_platform_main library_stack_trace)
        target_check_style(MM6)

        add_executable(MM8 MACOSX_BUNDLE ${MM7_ICON} ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})
        set_target_properties(MM8 PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/MM7Info.plist.in
            MACOSX_BUNDLE_ICON_FILE "AtlasIcon"
            MACOSX_BUNDLE_BUNDLE_NAME "Enroth Continuum MM8"
            MACOSX_BUNDLE_BUNDLE_VERSION "0.3.2"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "0.3.2"
            MACOSX_BUNDLE_LONG_VERSION_STRING "Enroth Continuum MM8 0.3.2"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.sklerosai.enrothcontinuum.mm8"
            MACOSX_BUNDLE_INFO_STRING "Opening-area MM8 playtest based on OpenEnroth."
            MACOSX_BUNDLE_COPYRIGHT "OpenEnroth and Enroth Continuum contributors (LGPL-3.0-or-later)")
        target_compile_definitions(MM8 PRIVATE EC_MM8_ONLY=1)
        target_link_libraries(MM8 PUBLIC application library_cli library_platform_main library_stack_trace)
        target_check_style(MM8)

        # Can't make install on OSX due to signing, dmg generation, etc
    else ()
        add_executable(OpenEnroth ${BIN_OPENENROTH_HEADERS} ${BIN_OPENENROTH_SOURCES})

        install(TARGETS OpenEnroth)
    endif()

    target_check_style(OpenEnroth)
    target_link_libraries(OpenEnroth PUBLIC application library_cli library_platform_main library_stack_trace)

    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT OpenEnroth)
endif()

if(OE_BUILD_TESTS)
    add_library(test_bin_mm8_options OBJECT Tests/MM8Options_ut.cpp OpenEnrothOptions.cpp)
    target_compile_definitions(test_bin_mm8_options PRIVATE EC_MM8_ONLY=1)
    target_link_libraries(test_bin_mm8_options PUBLIC testing_unit application_startup library_cli)
    target_check_style(test_bin_mm8_options)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_bin_mm8_options)
endif()
