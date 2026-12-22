cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

add_library(engine_mm8_executable STATIC
    MM8Executable.cpp MM8Executable.h
    MM8Resistance.cpp MM8Resistance.h MM8ItemTint.h
    MM8ClassRules.cpp MM8ClassRules.h MM8CreationRules.h
    MM8ArenaRules.cpp MM8ArenaRules.h
    MM8SpellRules.cpp MM8SpellRules.h
    MM8HouseMovies.cpp MM8HouseMovies.h
    MM8SpeechTakes.cpp MM8SpeechTakes.h
    MM8Portraits.cpp MM8Portraits.h
    MM8CreationItems.cpp MM8CreationItems.h
    MM8ItemRecord.cpp MM8ItemRecord.h
    MM8ChestRules.cpp MM8ChestRules.h
    MM8ItemUse.cpp MM8ItemUse.h
    MM8MapNotes.cpp MM8MapNotes.h
    MM8ArtifactCollection.cpp MM8ArtifactCollection.h
    MM8ArtifactEffects.cpp MM8ArtifactEffects.h MM8SkillItemBonuses.h

    MM8RegenerationRules.cpp MM8RegenerationRules.h
    MM8ConditionRules.cpp MM8ConditionRules.h
    MM8StorageState.cpp MM8Storage.h
    MM8Classes.h MM8Skills.h MM8Spells.h)
target_link_libraries(engine_mm8_executable PUBLIC engine_resources library_pe utility)
target_check_style(engine_mm8_executable)

add_library(engine_mm8_appearances STATIC MM8AppearanceCatalog.cpp MM8AppearanceCatalog.h
    MM8AppearanceManifest.cpp MM8AppearanceManifest.h MM8AppearanceIdentity.h MM8AppearanceScene.cpp MM8AppearanceScene.h
    MM8AppearanceRaster.cpp MM8AppearanceRaster.h)
target_link_libraries(engine_mm8_appearances PUBLIC library_image library_filesystem_interface library_json utility)
target_check_style(engine_mm8_appearances)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_appearances OBJECT Tests/MM8AppearanceCatalog_ut.cpp Tests/MM8AppearanceManifest_ut.cpp
        Tests/MM8AppearanceScene_ut.cpp Tests/MM8AppearanceRaster_ut.cpp)
    target_link_libraries(test_engine_mm8_appearances PUBLIC testing_unit engine_mm8_appearances library_filesystem_memory library_filesystem_proxy)
    target_check_style(test_engine_mm8_appearances)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_appearances)
endif()

add_library(engine_mm8_travel STATIC MM8TravelRules.cpp MM8TravelRules.h MM8TransitionRules.cpp MM8TransitionRules.h)
target_link_libraries(engine_mm8_travel PUBLIC engine_mm8_executable library_geometry utility)
target_check_style(engine_mm8_travel)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_travel OBJECT Tests/MM8TravelRules_ut.cpp Tests/MM8TransitionRules_ut.cpp)
    target_link_libraries(test_engine_mm8_travel PUBLIC testing_unit engine_mm8_travel)
    target_check_style(test_engine_mm8_travel)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_travel)
endif()

add_library(engine_mm8_roster STATIC
    MM8Roster.cpp MM8Roster.h
    MM8RosterRules.cpp MM8RosterRules.h
    MM8MasteryTraining.cpp MM8MasteryTraining.h
    MM8ClassForms.cpp MM8ClassForms.h
    MM8Dragoon.cpp MM8Dragoon.h
    MM8EnhancedMinotaur.cpp MM8EnhancedMinotaur.h
    MM8EnhancedMinotaurSettings.cpp MM8EnhancedMinotaurSettings.h
    MM8EnhancedMinotaurAdoption.cpp MM8EnhancedMinotaurAdoption.h
    MM8ClassFormIdentity.h
    MM8ClassFormManifest.cpp MM8ClassFormManifest.h
    MM8NativeClassEvent.cpp MM8NativeClassEvent.h
    MM8EventItemRemoval.cpp MM8EventItemRemoval.h
    MM8RosterActions.cpp MM8RosterActions.h
    MM8WorldSource.cpp MM8WorldSource.h
    MM8PersonalBuffs.cpp MM8PersonalBuffs.h
    MM8HazardRules.h
    MM8CharacterIdentity.h
    MM8CustomRecruits.cpp MM8CustomRecruits.h
    MM8Valkyrie.cpp MM8Valkyrie.h
    MM8RecruitCatalog.cpp MM8RecruitCatalog.h
    MM8PcNames.cpp MM8PcNames.h)
target_link_libraries(engine_mm8_roster PUBLIC engine_objects engine_serialization engine_mm8_combat_rules engine_mm8_appearances library_json
    library_filesystem_interface utility)
target_check_style(engine_mm8_roster)

add_library(engine_mm8_combat_rules STATIC MM8CombatRules.cpp MM8CombatRules.h
    MM8ArmorReduction.cpp MM8ArmorReduction.h
    MM8WeaponSlaying.cpp MM8WeaponSlaying.h MM8StatCondition.h MM8AgeStats.h MM8CannonRules.cpp MM8CannonRules.h MM8SpellAim.cpp MM8SpellAim.h)
target_link_libraries(engine_mm8_combat_rules PUBLIC engine_mm8_executable library_geometry library_random)
target_check_style(engine_mm8_combat_rules)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_executable OBJECT Tests/MM8ItemTint_ut.cpp Tests/MM8ArtifactCollection_ut.cpp Tests/MM8MapNotes_ut.cpp Tests/MM8Executable_ut.cpp Tests/MM8HouseMovies_ut.cpp Tests/MM8ChestRules_ut.cpp Tests/MM8Resistance_ut.cpp
        Tests/MM8ArenaRules_ut.cpp Tests/MM8ItemUse_ut.cpp)
    target_link_libraries(test_engine_mm8_executable PUBLIC testing_unit engine_mm8_executable)
    target_check_style(test_engine_mm8_executable)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_executable)

    add_library(test_engine_mm8_roster OBJECT Tests/MM8Dragoon_ut.cpp Tests/MM8EnhancedMinotaurSettings_ut.cpp Tests/MM8EnhancedMinotaur_ut.cpp Tests/MM8Roster_ut.cpp Tests/MM8RosterRules_ut.cpp Tests/MM8PcNames_ut.cpp Tests/MM8RecruitCatalog_ut.cpp Tests/MM8WorldSource_ut.cpp
        Tests/MM8CharacterState_ut.cpp Tests/MM8CustomRecruits_ut.cpp Tests/MM8MasteryTraining_ut.cpp Tests/MM8ClassForms_ut.cpp Tests/MM8ClassFormManifest_ut.cpp
        Tests/MM8NativeClassEvent_ut.cpp Tests/MM8EventItemRemoval_ut.cpp)
    target_link_libraries(test_engine_mm8_roster PUBLIC testing_unit engine_mm8_roster)
    target_check_style(test_engine_mm8_roster)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_roster)

    add_library(test_engine_mm8_combat_rules OBJECT Tests/MM8CombatRules_ut.cpp Tests/MM8WeaponSlaying_ut.cpp
        Tests/MM8ArmorReduction_ut.cpp
        Tests/MM8StatCondition_ut.cpp Tests/MM8AgeStats_ut.cpp Tests/MM8SpellPresentation_ut.cpp Tests/MM8CannonRules_ut.cpp Tests/MM8SpellAim_ut.cpp)
    target_link_libraries(test_engine_mm8_combat_rules PUBLIC testing_unit engine_mm8_combat_rules engine_spells)
    target_check_style(test_engine_mm8_combat_rules)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_combat_rules)
endif()

add_library(engine_mm8_service_rules STATIC MM8ServiceRules.cpp MM8ServiceRules.h MM8ShopRules.h MM8ServiceFeedback.h MM8BountyRules.cpp MM8BountyRules.h)
target_link_libraries(engine_mm8_service_rules PUBLIC engine_mm8_executable utility)
target_check_style(engine_mm8_service_rules)

add_library(engine_mm8_arcomage STATIC MM8ArcomageRules.cpp MM8ArcomageRules.h)
target_link_libraries(engine_mm8_arcomage PUBLIC engine engine_mm8_executable)
target_check_style(engine_mm8_arcomage)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_arcomage OBJECT Tests/MM8ArcomageRules_ut.cpp)
    target_link_libraries(test_engine_mm8_arcomage PUBLIC testing_unit engine_mm8_arcomage)
    target_check_style(test_engine_mm8_arcomage)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_arcomage)
endif()

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_service_rules OBJECT Tests/MM8ServiceRules_ut.cpp Tests/MM8BountyRules_ut.cpp)
    target_link_libraries(test_engine_mm8_service_rules PUBLIC testing_unit engine_mm8_service_rules)
    target_check_style(test_engine_mm8_service_rules)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_service_rules)
endif()

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_door_sounds OBJECT Tests/MM8DoorSounds_ut.cpp)
    target_link_libraries(test_engine_mm8_door_sounds PUBLIC testing_unit engine_serialization engine_mm8_executable)
    target_check_style(test_engine_mm8_door_sounds)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_door_sounds)

    add_library(test_engine_mm8_sounds OBJECT Tests/MM8Sounds_ut.cpp)
    target_link_libraries(test_engine_mm8_sounds PUBLIC testing_unit engine_serialization)
    target_check_style(test_engine_mm8_sounds)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_sounds)
endif()

add_library(engine_mm8_date_runtime STATIC MM8DateRuntime.cpp MM8DateRuntime.h MM8MapTimerRules.cpp MM8MapTimerRules.h)
target_link_libraries(engine_mm8_date_runtime PUBLIC engine_serialization utility)
target_check_style(engine_mm8_date_runtime)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_date_runtime OBJECT Tests/MM8DateRuntime_ut.cpp Tests/MM8MapTimerRules_ut.cpp)
    target_link_libraries(test_engine_mm8_date_runtime PUBLIC testing_unit engine_mm8_date_runtime)
    target_check_style(test_engine_mm8_date_runtime)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_date_runtime)
endif()

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_artifact_effects OBJECT Tests/MM8ArtifactEffects_ut.cpp Tests/MM8SkillItemBonuses_ut.cpp)
    target_link_libraries(test_engine_mm8_artifact_effects PUBLIC testing_unit engine_mm8_executable)
    target_check_style(test_engine_mm8_artifact_effects)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_artifact_effects)

    add_library(test_engine_mm8_passive_rules OBJECT Tests/MM8RegenerationRules_ut.cpp Tests/MM8ConditionRules_ut.cpp)
    target_link_libraries(test_engine_mm8_passive_rules PUBLIC testing_unit engine_mm8_executable)
    target_check_style(test_engine_mm8_passive_rules)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_passive_rules)
endif()

add_library(engine_mm8_data_fixes STATIC MM8DataFixes.cpp MM8DataFixes.h MM8MapFixes.cpp MM8MapFixes.h
    MM8MonsterPalettes.cpp MM8MonsterPalettes.h MM8QuestDataFixes.cpp MM8QuestDataFixes.h)
target_link_libraries(engine_mm8_data_fixes PUBLIC library_image library_lod library_lod_formats utility)
target_check_style(engine_mm8_data_fixes)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_data_fixes OBJECT Tests/MM8DataFixes_ut.cpp Tests/MM8MapFixes_ut.cpp
        Tests/MM8MonsterPalettes_ut.cpp Tests/MM8OverlayPolicy_ut.cpp Tests/MM8QuestDataFixes_ut.cpp)
    target_link_libraries(test_engine_mm8_data_fixes PUBLIC testing_unit engine_mm8_data_fixes)
    target_check_style(test_engine_mm8_data_fixes)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_data_fixes)
endif()
