cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

add_subdirectory(Renderer)

set(ENGINE_GRAPHICS_SOURCES
        
        BspRenderer.cpp
        Camera.cpp
        ClippingFunctions.cpp
        Collisions.cpp
        DecalBuilder.cpp
        FrameLimiter.cpp
        Image.cpp
        ImageLoader.cpp
        MM8AppearanceGraphics.cpp
        Indoor.cpp
        Lighting.cpp
        LightsStack.cpp
        LocationFunctions.cpp
        MM8OutdoorGeometry.cpp
        Outdoor.cpp
        Overlays.cpp
        ParticleEngine.cpp
        PortalFunctions.cpp
        Sprites.cpp
        TurnBasedOverlay.cpp
        Viewport.cpp
        Vis.cpp
        Weather.cpp)

set(ENGINE_GRAPHICS_HEADERS
        AtlasLayout.h
        BSPModel.h
        BspRenderer.h
        Camera.h
        ClippingFunctions.h
        Collisions.h
        DecalBuilder.h
        FaceEnums.h
        FrameLimiter.h
        Image.h
        ImageLoader.h
        MM8AppearanceGraphics.h
        Indoor.h
        Lighting.h
        LightsStack.h
        LocationFunctions.h
        MapWeather.h
        MM8OutdoorTiles.h
        MM8OutdoorGeometry.h
        Outdoor.h
        Overlays.h
        ParticleEngine.h
        PortalFunctions.h
        RenderEntities.h
        Sprites.h
        SpriteEnums.h
        SpriteEnumFunctions.h
        TurnBasedOverlay.h
        Viewport.h
        Vis.h
        Weather.h
        OutdoorTerrain.h
        OutdoorTerrain.cpp)

add_library(engine_graphics STATIC ${ENGINE_GRAPHICS_SOURCES} ${ENGINE_GRAPHICS_HEADERS})
target_check_style(engine_graphics)

target_link_libraries(engine_graphics
        PUBLIC
        engine
        engine_graphics_renderer
        engine_mm8_appearances
        utility
        library_serialization
        library_color
        library_image
        glm::glm
        OpenGL::GL
        libluajit
        sol2
        PRIVATE
        glad)

if(OE_BUILD_TESTS)
    add_library(test_engine_mm8_outdoor_geometry OBJECT Tests/MM8OutdoorGeometry_ut.cpp)
    target_link_libraries(test_engine_mm8_outdoor_geometry PUBLIC testing_unit engine_serialization)
    target_check_style(test_engine_mm8_outdoor_geometry)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_mm8_outdoor_geometry)
endif()
