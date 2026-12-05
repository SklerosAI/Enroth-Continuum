cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(GUI_UI_HOUSES_SOURCES
        MM8AdventurersInn.cpp
        Tavern.cpp
        Temple.cpp
        Training.cpp
        Transport.cpp
        MM6Guild.cpp
        MM6House.cpp
        MM6Shop.cpp
        MM6ShopPrices.cpp
        MM6ShopStock.cpp
        MM6SkillGuild.cpp
        MM6Arcomage.cpp
        MM6Tavern.cpp
        MM6Temple.cpp
        MM6Training.cpp
        MM6Transport.cpp
        MM6TransportRules.cpp
        Bank.cpp
        Jail.cpp
        MagicGuild.cpp
        TownHall.cpp
        MercenaryGuild.cpp
        Shops.cpp)

set(GUI_UI_HOUSES_HEADERS
        MM8AdventurersInn.h
        MM8InnLayout.h
        Tavern.h
        Temple.h
        Training.h
        Transport.h
        MM6Guild.h
        MM6House.h
        MM6Shop.h
        MM6ShopPrices.h
        MM6ShopStock.h
        MM6SkillGuild.h
        MM6Arcomage.h
        MM6Tavern.h
        MM6Temple.h
        MM6Training.h
        MM6Transport.h
        MM6TransportRules.h
        VendorRefreshMod.h
        Bank.h
        Jail.h
        MagicGuild.h
        TownHall.h
        MercenaryGuild.h
        Shops.h)

add_library(gui_ui_houses STATIC ${GUI_UI_HOUSES_SOURCES} ${GUI_UI_HOUSES_HEADERS})
target_check_style(gui_ui_houses)

target_link_libraries(gui_ui_houses PUBLIC engine_graphics engine_mm8_service_rules engine_mm8_travel engine_mm8_arcomage utility)

if(OE_BUILD_TESTS)
    add_library(test_gui_ui_houses_transport OBJECT Tests/MM6ShopPrices_ut.cpp Tests/MM6ShopStock_ut.cpp Tests/MM6Tavern_ut.cpp Tests/MM6Temple_ut.cpp Tests/MM6Training_ut.cpp Tests/MM6TransportRules_ut.cpp Tests/VendorRefreshMod_ut.cpp)
    target_link_libraries(test_gui_ui_houses_transport PUBLIC testing_unit gui_ui_houses)
    target_check_style(test_gui_ui_houses_transport)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_gui_ui_houses_transport)
endif()
