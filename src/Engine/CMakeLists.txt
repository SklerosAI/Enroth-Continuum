cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_SOURCES
        AtomicSaveFile.cpp
        AssetsManager.cpp
        AttackList.cpp
        Conditions.cpp
        CrashAutosave.cpp
        Engine.cpp
        EngineGlobals.cpp
        EngineIocContainer.cpp
        GpuHints.cpp
        Interaction.cpp
        Localization.cpp
        MapEnums.cpp
        MM7/MM7AtomicSaveFile.cpp
        MM7/MM7SaveValidation.cpp
        MM8/MM8SaveQuarantine.cpp
        MM8/MM8SessionFile.cpp
        MM8/MM8FortuneState.cpp
        MM8/MM8Storage.cpp
        MM8/MM8SessionResources.cpp
        MM8/MM8SessionPersistence.cpp
        MM8/MM8RosterAdmission.cpp
        MM8/MM8SessionProfile.cpp
        MM8/MM8SessionRestore.cpp
        MM8/MM8PartyDeath.cpp
        MM8/MM8Arena.cpp
        MM8/MM8ArenaTorch.cpp
        MM8/MM8Bounty.cpp
        MM8/MM8Seer.cpp
        MM8/MM8Currency.cpp
        MM8/MM8CharacterClass.cpp
        MM8/MM8ClassEventAdmission.cpp
        MM8/MM8DragoonPromotions.cpp
        MM8/MM8PromotionBindings.cpp
        MM8/MM8PromotionManifest.cpp
        MM8/MM8SessionPack.cpp
        MM8/MM8PromotionQuestStage.cpp
        MM8/MM8PromotionQuest.cpp
        MM8/MM8QuestMutationSource.cpp
        MM8/MM8SpecialJump.cpp
        MM8/MM8UnicornKing.cpp
        MM8/MM8TravelDeparture.cpp
        Mods/ArcomageArtifacts.cpp
        Mods/MinotaurItemArt.cpp
        Mods/MinotaurCleric.cpp
        Mods/PrivateMods.cpp
        Mods/MM8PrivateMods.cpp
        Party.cpp
        PartyCharacters.cpp
        PartyEnums.cpp
        PartyPlacement.cpp
        PriceCalculator.cpp
        SaveLoad.cpp
        SpellFxRenderer.cpp
        Timer.cpp
        mm7_data.cpp
        mm7text_ru.cpp
        stru314.cpp
        Seasons.cpp)

set(ENGINE_HEADERS
        AtomicSaveFile.h
        MM8/MM8SaveQuarantine.h
        MM8/MM8SessionFile.h
        MM8/MM8FortuneState.h
        MM8/MM8SessionCompatibility.h
        MM8/MM8SessionResources.h
        MM8/MM8SessionPersistence.h
        MM8/MM8RosterAdmission.h
        MM8/MM8SessionProfile.h
        MM8/MM8PartyServices.h
        MM8/MM8SessionRestore.h
        MM8/MM8PartyDeath.h
        MM8/MM8Arena.h
        MM8/MM8ArenaTorch.h
        MM8/MM8Bounty.h
        MM8/MM8Seer.h
        MM8/MM8Currency.h
        MM8/MM8CharacterClass.h
        MM8/MM8ClassEventAdmission.h
        MM8/MM8EventFeedback.h
        MM8/MM8Sounds.h
        MM8/MM8Fog.h
        MM8/MM8OutdoorSky.h
        MM8/MM8PromotionBindings.h
        MM8/MM8PromotionManifest.h
        MM8/MM8SessionPack.h
        MM8/MM8PromotionQuestStage.h
        MM8/MM8PromotionQuest.h
        MM8/MM8QuestMutationSource.h
        MM8/MM8SpecialJump.h
        MM8/MM8UnicornKing.h
        MM8/MM8TravelDeparture.h
        ArenaEnumFunctions.h
        ArenaEnums.h
        AssetsManager.h
        AttackList.h
        Conditions.h
        CrashAutosave.h
        Engine.h
        EngineCallObserver.h
        EngineEnums.h
        EngineGlobals.h
        EngineIocContainer.h
        HitMap.h
        Interaction.h
        Localization.h
        LocalizationEnums.h
        LocationInfo.h
        MapEnumFunctions.h
        MapEnums.h
        MM7/MM7AtomicSaveFile.h
        MM7/MM7SaveValidation.h
        Mods/ArcomageArtifacts.h
        Mods/HorseshoeSkillPoints.h
        Mods/MinotaurEquipment.h
        Mods/MinotaurItemArt.h
        Mods/MinotaurCleric.h
        Mods/PrivateMods.h
        Mods/MM8PrivateMods.h
        Party.h
        PartyCharacters.h
        PartyEnums.h
        PartyPlacement.h
        Pid.h
        PriceCalculator.h
        SaveLoad.h
        SpawnPoint.h
        SpellFxRenderer.h
        Timer.h
        mm7_data.h
        mm7text_ru.h
        stru314.h
        Seasons.h)

add_library(engine STATIC ${ENGINE_SOURCES} ${ENGINE_HEADERS})
target_check_style(engine)

target_link_libraries(engine
        PUBLIC
        library_pe
        engine_data
        engine_graphics
        engine_graphics_renderer
        engine_objects
        engine_serialization
        engine_spells
        engine_tables
        engine_turn_engine
        engine_events
        engine_mm6_executable
        engine_mm8_roster
        engine_mm8_service_rules
        engine_random
        engine_resources
        core_time
        library_compression
        library_logger
        library_stack_trace
        library_serialization
        library_color
        library_lod_formats
        library_buildinfo
        library_filesystem_embedded
        library_filesystem_merging
        library_filesystem_masking
        library_filesystem_native
        library_filesystem_lowercase
        library_filesystem_proxy
        resources
        utility)

# These values are consumed only by Engine.cpp. A revision change must not invalidate every engine object.
set_property(SOURCE Engine.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        PROJECT_VERSION="${PROJECT_VERSION}"
        OE_BUILD_COMPILER="${CMAKE_CXX_COMPILER_ID}"
        OE_BUILD_PLATFORM="${OE_BUILD_PLATFORM}"
        OE_BUILD_ARCHITECTURE="${OE_BUILD_ARCHITECTURE}")

add_library(engine_mm7_data_fixes STATIC MM7/MM7DataFixes.cpp MM7/MM7DataFixes.h)
target_link_libraries(engine_mm7_data_fixes PUBLIC utility)
target_check_style(engine_mm7_data_fixes)

add_subdirectory(Data)
add_subdirectory(Components)
add_subdirectory(Evt)
add_subdirectory(Graphics)
add_subdirectory(Objects)
add_subdirectory(MM6)
add_subdirectory(MM8)
add_subdirectory(Random)
add_subdirectory(Resources)
add_subdirectory(Snapshots)
add_subdirectory(Spells)
add_subdirectory(Tables)
add_subdirectory(TurnEngine)

if(OE_BUILD_TESTS)
    add_library(test_engine_party_characters OBJECT Tests/PartyCharacters_ut.cpp)
    target_link_libraries(test_engine_party_characters PUBLIC testing_unit engine)
    target_check_style(test_engine_party_characters)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_party_characters)

    add_library(test_engine_atomic_save OBJECT Tests/AtomicSaveFile_ut.cpp MM8/Tests/MM8SessionProfile_ut.cpp
        MM8/Tests/MM8RosterAdmission_ut.cpp
        MM8/Tests/MM8PartyDeath_ut.cpp MM8/Tests/MM8SpecialJump_ut.cpp
        MM8/Tests/MM8Arena_ut.cpp MM8/Tests/MM8Currency_ut.cpp)
    target_link_libraries(test_engine_atomic_save PUBLIC testing_unit engine)
    target_check_style(test_engine_atomic_save)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_atomic_save)

    add_library(test_engine_mm8_promotion_quests OBJECT
        MM8/Tests/MM8PromotionBindings_ut.cpp MM8/Tests/MM8PromotionQuestStage_ut.cpp
        MM8/Tests/MM8QuestMutationSource_ut.cpp MM8/Tests/MM8DragoonPromotions_ut.cpp MM8/Tests/MM8SessionPack_ut.cpp MM8/Tests/MM8ClassEventAdmission_ut.cpp)
    target_link_libraries(test_engine_mm8_promotion_quests PUBLIC testing_unit engine)
    target_check_style(test_engine_mm8_promotion_quests)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_promotion_quests)

    add_library(test_engine_mm8_private OBJECT Mods/MM8ModSelection_ut.cpp Mods/MM8PrivateMods_ut.cpp)
    target_link_libraries(test_engine_mm8_private PUBLIC testing_unit engine)
    target_check_style(test_engine_mm8_private)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_private)
    add_library(test_engine_horseshoe_skill_points OBJECT Mods/HorseshoeSkillPoints_ut.cpp)
    target_link_libraries(test_engine_horseshoe_skill_points PUBLIC testing_unit engine)
    target_check_style(test_engine_horseshoe_skill_points)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_horseshoe_skill_points)

    set(TEST_ENGINE_SOURCES
            Tests/Mm7TextRu_ut.cpp
            MM7/Tests/MM7AtomicSaveFile_ut.cpp
            MM7/Tests/MM7SaveValidation_ut.cpp
            Mods/PrivateMods_ut.cpp)

    add_library(test_engine OBJECT ${TEST_ENGINE_SOURCES})
    target_link_libraries(test_engine PUBLIC testing_unit engine)

    target_check_style(test_engine)

    target_link_libraries(OpenEnroth_GameTest PUBLIC test_engine)
endif()
