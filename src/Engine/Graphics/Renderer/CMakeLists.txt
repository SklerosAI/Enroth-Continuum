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
        WorldTextureArray.h
        WorldTextureSettings.h)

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
    # WorldTextureSettings.h is header-only and GL-free, so the test needs only the color type.
    add_library(test_engine_graphics_renderer OBJECT Tests/WorldTextureSettings_ut.cpp Tests/WorldTextureArray_ut.cpp)
    target_link_libraries(test_engine_graphics_renderer PUBLIC testing_unit library_color)
    target_check_style(test_engine_graphics_renderer)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_engine_graphics_renderer)
endif()
