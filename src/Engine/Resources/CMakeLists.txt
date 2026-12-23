cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_RESOURCES_SOURCES
        EngineFileSystem.cpp
        LOD.cpp
        ResourceManager.cpp
        TileGenerator.cpp)

set(ENGINE_RESOURCES_HEADERS
        EngineFileSystem.h
        LOD.h
        ResourceManager.h
        TileGenerator.h)

add_library(engine_resources STATIC ${ENGINE_RESOURCES_SOURCES} ${ENGINE_RESOURCES_HEADERS})
add_library(engine_resource_archive STATIC GameResourceArchive.cpp GameResourceArchive.h)
target_link_libraries(engine_resource_archive PUBLIC library_lod library_lod_formats library_filesystem_interface utility)
target_check_style(engine_resource_archive)
target_link_libraries(engine_resources PUBLIC engine_tables library_image library_json library_lod library_lod_formats
    library_logger library_filesystem_interface library_filesystem_lowercase library_filesystem_native utility engine_mm6_data_fixes engine_mm7_data_fixes engine_mm8_data_fixes engine_mm6_game_archives engine_resource_archive)
target_check_style(engine_resources)
