cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_SERIALIZATION_SOURCES
        ../MM6/MM6Archive.cpp
        CompositeSnapshots.cpp
        EntitySnapshots.cpp
        EnumSnapshots.cpp
        MM8OverlaySnapshot.cpp
        MM8PartyBuffs.cpp
        MM8PartyRecord.cpp
        MM8NpcState.cpp
        MM8NpcResources.cpp
        MM8SessionRng.cpp
        MM8PartyGlobals.cpp
        MM8PartyServices.cpp
        MM8PartyContinuation.cpp
        MM8SpriteCarrier.cpp
        MM8PartyItemStores.cpp
        MM8PartyFieldProjection.cpp
        MM8NewSessionBacking.cpp
        MM8SessionBacking.cpp
        MM8SessionSchema.cpp
        MM8ForkState.cpp
        MM8ClassFormState.cpp
        MM8AppearanceState.cpp
        MM8ExtendedRoster.cpp
        MM8ExtendedSession.cpp
        MM8FreshPartyCapture.cpp
        MM8FreshSessionCapture.cpp
        MM8StagedSession.cpp
        MM8IndoorGeometry.cpp
        MM8MapDecode.cpp
        MM8MapEntityReferences.cpp
        MM8BeaconResources.cpp
        MM8SaveThumbnail.cpp
        MM8SessionHeader.cpp
        MM8SessionClock.cpp
        MM8DateSchedule.cpp
        MM8CapturePreparation.cpp
        MM8PartyHeader.cpp
        MM8CharacterResources.cpp
        MM8CharacterPresentation.cpp
        MM8CharacterBeacons.cpp
        MM8CharacterSnapshot.cpp
        MM8CharacterResistances.cpp
        MM8CharacterBuffs.cpp
        MM8CharacterUsage.cpp
        MM8ChestSnapshot.cpp
        MM8CharacterRecord.cpp
        MM8ItemSnapshot.cpp
        MM8LiveItems.cpp
        MM8InventorySnapshot.cpp
        MM8SaveEnvelope.cpp
        MM8RosterExtrasSnapshot.cpp
        MM6IndoorSnapshot.cpp
        MM6OutdoorDeltaSnapshot.cpp
        MM6OutdoorSnapshot.cpp
        TableSerialization.cpp)

set(ENGINE_SERIALIZATION_HEADERS
        ../MM6/MM6Archive.h
        CompositeSnapshots.h
        EntitySnapshots.h
        EnumSnapshots.h
        MM8OverlaySnapshot.h
        MM8PartyBuffs.h
        MM8PartyRecord.h
        MM8NpcState.h
        MM8NpcResources.h
        MM8SessionRng.h
        MM8PartyGlobals.h
        MM8PartyServices.h
        MM8PartyContinuation.h
        MM8SpriteCarrier.h
        MM8PartyItemStores.h
        MM8PartyFieldProjection.h
        MM8NewSessionBacking.h
        MM8SessionBacking.h
        MM8SessionSchema.h
        MM8ForkState.h
        MM8ClassFormState.h
        MM8AppearanceState.h
        MM8ExtendedRoster.h
        MM8ExtendedSession.h
        MM8FreshPartyCapture.h
        MM8FreshSessionCapture.h
        MM8StagedSession.h
        MM8IndoorGeometry.h
        MM8MapDecode.h
        MM8MapEntityReferences.h
        MM8BeaconResources.h
        MM8SaveThumbnail.h
        MM8SessionHeader.h
        MM8SessionClock.h
        MM8DateSchedule.h
        MM8CapturePreparation.h
        MM8PartyHeader.h
        MM8CharacterResources.h
        MM8CharacterPresentation.h
        MM8CharacterBeacons.h
        MM8CharacterSnapshot.h
        MM8CharacterResistances.h
        MM8CharacterBuffs.h
        MM8CharacterUsage.h
        MM8ChestSnapshot.h
        MM8CharacterRecord.h
        MM8ItemSnapshot.h
        MM8LiveItems.h
        MM8InventorySnapshot.h
        MM8SaveEnvelope.h
        MM8RosterExtrasSnapshot.h
        MM6IndoorSnapshot.h
        MM6OutdoorDeltaSnapshot.h
        MM6OutdoorSnapshot.h
        TableSerialization.h)

add_library(engine_serialization STATIC ${ENGINE_SERIALIZATION_SOURCES} ${ENGINE_SERIALIZATION_HEADERS})
target_link_libraries(engine_serialization PUBLIC engine engine_mm8_appearances engine_mm6_save_container engine_mm6_outdoor_wire library_binary library_snapshots)
target_check_style(engine_serialization)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_item_snapshot OBJECT Tests/MM8ItemSnapshot_ut.cpp Tests/MM8ItemLeaves_ut.cpp Tests/MM8ChestSnapshot_ut.cpp)
    target_link_libraries(test_engine_mm8_item_snapshot PUBLIC testing_unit engine_serialization)
    target_check_style(test_engine_mm8_item_snapshot)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_item_snapshot)
    add_library(test_engine_mm8_party_globals OBJECT
        Tests/MM8PartyGlobals_ut.cpp
        Tests/MM8PartyServices_ut.cpp
        Tests/MM8SessionSchema_ut.cpp
        Tests/MM8SessionResources_ut.cpp
        Tests/MM8ForkState_ut.cpp Tests/MM8ClassFormState_ut.cpp Tests/MM8AppearanceState_ut.cpp
        Tests/MM8ExtendedRoster_ut.cpp
        Tests/MM8ExtendedSession_ut.cpp
        Tests/MM8MapPreflight_ut.cpp
        Tests/MM8IndoorGeometry_ut.cpp
        Tests/MM8MapDecode_ut.cpp
        Tests/MM8ActorSpellWire_ut.cpp
        Tests/MM8SpriteSpellWire_ut.cpp
        Tests/MM8MapEntityReferences_ut.cpp
        Tests/MM8PartyFieldProjection_ut.cpp
        Tests/MM8NewSessionBacking_ut.cpp
        Tests/MM8SessionBacking_ut.cpp
        Tests/MM8SaveThumbnail_ut.cpp
        Tests/MM8SessionHeader_ut.cpp
        Tests/MM8SessionClock_ut.cpp
        Tests/MM8DateSchedule_ut.cpp
        Tests/MM8PartyItemStores_ut.cpp
        Tests/MM8PartyContinuation_ut.cpp
        Tests/MM8PartyBuffs_ut.cpp
        Tests/MM8NpcState_ut.cpp
        Tests/MM8NpcResources_ut.cpp
        Tests/MM8SessionRng_ut.cpp
        Tests/MM8BeaconResources_ut.cpp
        Tests/MM8OverlaySnapshot_ut.cpp
        Tests/MM8CapturePreparation_ut.cpp
        Tests/MM8PartyHeader_ut.cpp
        Tests/MM8CharacterResources_ut.cpp
        Tests/MM8CharacterPresentation_ut.cpp
        Tests/MM8CharacterBeacons_ut.cpp)
    target_link_libraries(test_engine_mm8_party_globals PUBLIC testing_unit engine_serialization)
    target_check_style(test_engine_mm8_party_globals)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_party_globals)
    add_library(test_engine_serialization OBJECT Tests/MM6IndoorSnapshot_ut.cpp Tests/MM6MonsterList_ut.cpp Tests/MM6OutdoorDeltaSnapshot_ut.cpp Tests/MM6TileTable_ut.cpp Tests/MM7ChestSnapshot_ut.cpp Tests/MM8PartyRecord_ut.cpp Tests/MM8CharacterStatusSnapshot_ut.cpp Tests/MM8CharacterSnapshot_ut.cpp Tests/MM8CharacterFlagsSnapshot_ut.cpp Tests/MM8CharacterResistances_ut.cpp Tests/MM8CharacterBuffs_ut.cpp Tests/MM8CharacterUsage_ut.cpp Tests/MM8CharacterRecord_ut.cpp Tests/MM8InventoryRecord_ut.cpp Tests/MM8InventorySnapshot_ut.cpp Tests/MM8SaveEnvelope_ut.cpp Tests/MM8RosterExtrasSnapshot_ut.cpp Tests/MM8MapDeltas_ut.cpp Tests/MM8Maps_ut.cpp Tests/MM8ResourceCensus_ut.cpp Tests/MM8Tables_ut.cpp Tests/MM8TerrainLiquid_ut.cpp)
    target_link_libraries(test_engine_serialization PUBLIC testing_unit engine_serialization)
    target_check_style(test_engine_serialization)

    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_serialization)
endif()
