cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(GUI_UI_SOURCES
        ItemGrid.cpp
        NPCTopics.cpp
        UISpellbook.cpp
        UIBooks.cpp
        UICharacter.cpp
        MM6CharacterScreen.cpp
        MM8Paperdoll.cpp
        MM8SkillScreen.cpp
        MM6Spellbook.cpp
        MM6NpcDialogue.cpp
        MM6StreetNpcTalk.cpp
        UIChest.cpp
        UIMonsterLoot.cpp
        MM6FortunesTurn.cpp
        MM8FortunesTurn.cpp
        UICredits.cpp
        UIDialogue.cpp
        UIBranchlessDialogue.cpp
        UIGame.cpp
        MM7SessionMods.cpp
        UIGameOver.cpp
        UIHouses.cpp
        MM6HouseServiceData.cpp
        MM6RoomDescriptors.cpp
        MM6TransitionDialog.cpp
        MM6SaveLoadMenu.cpp
        MM8SaveLoadMenu.cpp
        UIInventory.cpp
        UIMainMenu.cpp
        UIPartyCreation.cpp
        MM8PartyCreation.cpp
        MM8Hud.cpp
        MM8Spellbook.cpp
        UIPopup.cpp
        UIQuickReference.cpp
        UIRest.cpp
        UISaveLoad.cpp
        UISpell.cpp
        UIStatusBar.cpp
        UITransition.cpp
        UIMessageScroll.cpp)

set(GUI_UI_HEADERS
        ItemGrid.h
        NPCTopics.h
        UISpellbook.h
        UIBooks.h
        UICharacter.h
        MM6CharacterScreen.h
        MM6MonsterPopup.h
        MM6Spellbook.h
        MM6NpcDialogue.h
        MM6StreetNpcTalk.h
        MM6PaperdollArt.h
        MM8Paperdoll.h
        MM8SkillScreen.h
        UIChest.h
        MM8ChestLayout.h
        UIMonsterLoot.h
        MM6FortunesTurn.h
        MM8FortunesTurn.h
        UICredits.h
        UIDialogue.h
        UIBranchlessDialogue.h
        UIGame.h
        MM7SessionMods.h
        UIGameOver.h
        UIHouseEnums.h
        UIHouses.h
        MM6HouseServiceData.h
        MM6GameMenuLayout.h
        MM6PartyCreationLayout.h
        MM6RoomDescriptors.h
        MM6TransitionDialog.h
        MM6SaveLoadMenu.h
        MM8SaveLoadMenu.h
        MainMenuResources.h
        UIInventory.h
        UIMainMenu.h
        UIPartyCreation.h
        MM8PartyCreation.h
        MM8Hud.h
        MM8Spellbook.h
        UIPopup.h
        UIQuickReference.h
        UIRest.h
        UISaveLoad.h
        UISpell.h
        UIStatusBar.h
        UITransition.h
        UIMessageScroll.h)

add_library(gui_ui STATIC ${GUI_UI_SOURCES} ${GUI_UI_HEADERS})
target_check_style(gui_ui)

target_link_libraries(gui_ui
        PUBLIC
        gui_ui_books
        gui_ui_houses
        arcomage
        core_serialization
        engine_mm8_executable
        engine_mm8_appearances
        engine_spells
        utility)

add_subdirectory(Books)
add_subdirectory(Houses)

if(OE_BUILD_TESTS)
    add_library(test_gui_ui_mm6_rooms OBJECT Tests/MM6HouseServiceData_ut.cpp Tests/MM6RoomDescriptors_ut.cpp Tests/MM6TransitionDialog_ut.cpp)
    target_link_libraries(test_gui_ui_mm6_rooms PUBLIC testing_unit gui_ui)
    target_check_style(test_gui_ui_mm6_rooms)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_gui_ui_mm6_rooms)
endif()
