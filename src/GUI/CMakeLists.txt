cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(GUI_SOURCES
        GUIButton.cpp
        GUIEnums.cpp
        GUIFont.cpp
        GUIProgressBar.cpp
        GUIMessageQueue.cpp
        GUIWindow.cpp)

set(GUI_HEADERS
        GUIButton.h
        GUIDialogues.h
        GUIEnums.h
        GUIFont.h
        GUIProgressBar.h
        GUIMessageQueue.h
        GUIWindow.h
        HudFrameResources.h
        HudNavigationResources.h
        MM6HudBookControls.h
        MM6HudLayout.h
        MM8HudLayout.h)

add_library(gui STATIC ${GUI_SOURCES} ${GUI_HEADERS})
target_check_style(gui)

target_link_libraries(gui PUBLIC gui_ui engine utility library_diagnostics)

if(OE_BUILD_TESTS)
    add_library(test_gui_mm8_hud_layout OBJECT Tests/MM8HudLayout_ut.cpp)
    target_link_libraries(test_gui_mm8_hud_layout PUBLIC testing_unit library_image library_lod library_lod_formats library_geometry)
    target_check_style(test_gui_mm8_hud_layout)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_gui_mm8_hud_layout)
endif()

add_subdirectory(UI)
add_subdirectory(Overlay)
