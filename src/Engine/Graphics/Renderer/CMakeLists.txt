cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(ENGINE_GRAPHICS_RENDERER_SOURCES
        BaseRenderer.cpp
        NullRenderer.cpp
        OpenGLRenderer.cpp
        OpenGLShader.cpp
        OpenGLShaderParams.cpp
        Renderer.cpp
        RendererEnums.cpp
        RendererFactory.cpp)

set(ENGINE_GRAPHICS_RENDERER_HEADERS
        BaseRenderer.h
        OpenGLVertexBuffer.h
        NullRenderer.h
        OpenGLRenderer.h
        OpenGLShader.h
        OpenGLShaderParams.h
        Renderer.h
        RendererEnums.h
        RendererFactory.h
        TextureRenderId.h
        WorldTextureScale.h)

add_library(engine_graphics_renderer STATIC ${ENGINE_GRAPHICS_RENDERER_SOURCES} ${ENGINE_GRAPHICS_RENDERER_HEADERS})
target_check_style(engine_graphics_renderer)

target_link_libraries(engine_graphics_renderer
        PUBLIC
        engine
        engine_graphics
        utility
        library_serialization
        library_color
        library_image
        glm::glm
        OpenGL::GL
        engine_graphics
        PRIVATE
        glad
        library_filesystem_sub
        library_preprocessor)

if(OE_BUILD_TESTS)
    add_library(test_engine_world_texture_scale OBJECT Tests/WorldTextureScale_ut.cpp)
    target_link_libraries(test_engine_world_texture_scale PUBLIC testing_unit)
    target_check_style(test_engine_world_texture_scale)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_world_texture_scale)
endif()
