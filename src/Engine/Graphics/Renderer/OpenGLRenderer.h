#pragma once

#include <array>
#include <memory>
#include <string>
#include <map>
#include <span>
#include <vector>

#include <glad/gl.h> // NOLINT: this is not a C system include.
#include <glm/glm.hpp>

#include "Engine/Graphics/FrameLimiter.h"
#include "BaseRenderer.h"

#include "Library/Color/Colorf.h"
#include "Library/Geometry/Vec.h"

#include "OpenGLVertexBuffer.h"
#include "OpenGLShader.h"
#include "OpenGLShaderParams.h"

class PlatformOpenGLContext;

class OpenGLRenderer : public BaseRenderer {
 public:
    OpenGLRenderer(
        std::shared_ptr<GameConfig> config,
        DecalBuilder *decal_builder,
        SpellFxRenderer *spellfx,
        std::shared_ptr<ParticleEngine> particle_engine,
        Vis *vis
    );
    virtual ~OpenGLRenderer();

    virtual void Initialize() override;

    /** Existing world arrays for explicit hidden sampler experiments. Does not create or mutate textures. */
    std::vector<GLuint> worldTextureArraysForTest() const {
        std::vector<GLuint> result;
        for (GLuint texture : terraintextures)
            if (texture) result.push_back(texture);
        for (GLuint texture : outbuildtextures)
            if (texture) result.push_back(texture);
        for (GLuint texture : bsptextures)
            if (texture) result.push_back(texture);
        return result;
    }

    std::vector<GLuint> indoorTextureArraysForTest() const {
        return {std::begin(bsptextures), std::end(bsptextures)};
    }

    /** Outdoor model arrays indexed by each face's texture unit, zero for unused arrays. */
    std::vector<GLuint> outdoorModelTextureArraysForTest() const {
        return {std::begin(outbuildtextures), std::end(outbuildtextures)};
    }

    /** Width, first GPU vertex, vertex count and texture id of each mixed-size MM6 terrain batch. */
    std::array<std::array<int, 4>, 8> terrainBatchesForTest() const {
        std::array<std::array<int, 4>, 8> result{};
        for (int i = 0; i < 8; i++)
            result[i] = {static_cast<int>(terraintexturesizes[i]), _terrainBatchOffsets[i], _terrainBatchCounts[i], static_cast<int>(terraintextures[i])};
        return result;
    }

    /** Anisotropic filtering support and device limit probed once at initialization. */
    bool supportsAnisotropyForTest() const { return _supportsAnisotropy; }
    float maxAnisotropyForTest() const { return _maxAnisotropy; }

    /** World arrays that fell back from mipmapped to linear sampling since startup. */
    int worldTextureFallbacksForTest() const { return _worldTextureFallbacks; }

    /** Whether the current terrain arrays hold premultiplied land layers. */
    bool terrainPremultipliedLandForTest() const { return _terrainPremultipliedLand; }

    /** Hidden real-GPU game tests only, see test/Bin/GameTest/RendererBitmapIntegrityForTest.h. */
    friend struct OpenGLRendererTestAccess;

    virtual RgbaImage ReadScreenPixels() override;
    virtual void ClearTarget(Color uColor) override;
    virtual void Present() override;

    virtual void BeginLines2D() override;
    virtual void EndLines2D() override;
    virtual void RasterLine2D(Pointi a, Pointi b, Color acolor, Color bcolor) override;

    virtual void BeginScene3D() override;

    virtual void DrawProjectile(float srcX, float srcY, float a3, float a4,
                                float dstX, float dstY, float a7, float a8,
                                GraphicsImage *texture) override;

    virtual TextureRenderId CreateTexture(RgbaImageView image) override;
    virtual TextureRenderId CreateIndexedTexture(GrayscaleImageView image) override;
    virtual void DeleteTexture(TextureRenderId id) override;

    virtual void BeginScene2D() override;
    virtual void ScreenFade(Color color, float t) override;

    virtual void SetUIClipRect(const Recti &rect) override;
    virtual void ResetUIClipRect() override;

    virtual void DrawQuad2D(GraphicsImage *texture, const Recti &srcRect, const Recti &dstRect, Color color) override;
    virtual void DrawImage(GraphicsImage *, const Recti &rect, int paletteid = 0, Color colourmask = colorTable.White) override;

    virtual void BlendTextures(int a2, int a3, GraphicsImage *a4, GraphicsImage *a5, int t,
                               int start_opacity, int end_opacity) override;

    virtual void BeginTextNew(GraphicsImage *texture) override;
    virtual void EndTextNew() override;
    virtual void DrawTextNew(const Recti &srcRect, const Recti &dstRect, const TextColors &colors) override;

    virtual void DrawOutdoorBuildings() override;

    virtual void DrawIndoorSky(int uNumVertices, int uFaceID) override;
    virtual void DrawOutdoorSky() override;
    virtual void DrawOutdoorTerrain() override;

    virtual RgbaImage MakeViewportScreenshot(const int width, const int height) override;
    virtual RgbaImage MakeFullScreenshot() override;

    virtual void BeginDecals() override;
    virtual void EndDecals() override;
    virtual void DrawDecal(Decal *pDecal, float z_bias) override;

    virtual void DrawIndoorFaces() override;

    virtual void ReleaseTerrain() override;
    virtual void ReleaseBSP() override;

    virtual void DrawTwodVerts() override;
    void DrawBillboards();

    virtual bool Reinitialize(bool firstInit) override;
    virtual bool ReloadShaders() override;

    virtual void flushAndScale() override;
    virtual void swapBuffers() override;

    virtual void beginOverlays() override;
    virtual void endOverlays() override;

 protected:
    virtual void DoRenderBillboards_D3D() override;
    void SetBillboardBlendOptions(RenderBillboardD3D::OpacityType a1);

    void DrawOutdoorSkyPolygon(int numVertices, GraphicsImage *texture, int dimmingLevel);
    void DrawIndoorSkyPolygon(int uNumVertices, GraphicsImage *texture, int dimmingLevel);
    void DrawForcePerVerts();

    void SetFogParametersGL();

    void ensurePaletteTexture();

    /** One layer of a world texture array. `pixels` is RGBA8 of the array's size and must outlive the build. */
    struct WorldTextureLayer {
        int layer = 0;
        const void *pixels = nullptr;
    };

    /**
     * Defines level 0 of the bound world texture array and uploads `layers`, through raw GL entry points.
     *
     * @return                          Whether allocation and upload succeeded, and compressed storage is really
     *                                  compressed when `compress` is set.
     */
    bool allocateAndUploadWorldTextureArray(int width, int height, int layerCount, bool compress,
                                            std::span<const WorldTextureLayer> layers);

    /**
     * Allocates, uploads and samples the world texture array bound to `GL_TEXTURE_2D_ARRAY` on the active unit,
     * following `compress_world_textures`, `world_texture_mipmaps` and `world_texture_anisotropy`. A failed compressed
     * upload or mip generation retries uncompressed from `layers`. If mip generation still fails, the array keeps its
     * valid base level with linear filtering and the fallback is counted and logged.
     */
    void buildWorldTextureArray(int width, int height, int layerCount, bool repeat, std::span<const WorldTextureLayer> layers);
    /**
     * @param name                      Bitmap of an outdoor model face.
     * @return                          Its array and layer as `unit << 8 | layer`. A new bitmap gets the next available
     *                                  layer. `wtrtyl` retains the animated water at array zero, layer zero.
     */
    int outdoorModelTextureSlot(const std::string &name);
    void updateOutdoorModelTextureArrays();

    bool _supportsS3tc = false;
    bool _supportsAnisotropy = false;
    float _maxAnisotropy = 1.0f;
    int _worldTextureFallbacks = 0;
    bool _terrainPremultipliedLand = false;

    void _initImGui();
    void _shutdownImGui();
    void _initWaterTiles();

    FrameLimiter _frameLimiter;

    // these are the view and projection matrices for submission to shaders
    glm::mat4 projmat = glm::mat4x4(1);
    glm::mat4 viewmat = glm::mat4x4(1);
    void _set_3d_projection_matrix();
    void _set_3d_modelview_matrix();
    void _set_ortho_projection(bool gameviewport = false);
    void _set_ortho_modelview();

    Recti clipRect;

    int GL_lastboundtex = 0;

    int GPU_MAX_TEX_SIZE = 0;
    int GPU_MAX_TEX_LAYERS = 0;
    int GPU_MAX_TEX_UNITS = 0;
    int GPU_MAX_UNIFORM_COMP = 0;
    int GPU_MAX_TOTAL_TEXTURES = 0;

    OpenGLShader terrainshader;
    OpenGLShader outbuildshader;
    OpenGLShader bspshader;
    OpenGLShader textshader;
    OpenGLShader lineshader;
    OpenGLShader twodshader;
    OpenGLShader billbshader;
    OpenGLShader decalshader;
    OpenGLShader forcepershader;

    // terrain shader
    OpenGLVertexBuffer<ShaderVertex> _terrainBuffer;
    std::array<ShaderVertex, 127 * 127 * 6> _terrainVertices;
    std::array<int, 8> _terrainBatchOffsets{};
    std::array<int, 8> _terrainBatchCounts{};
    bool _terrainUsesSizeBatches = false;
    // all terrain textures are square
    GLuint terraintextures[8]{};
    unsigned int numterraintexloaded[8]{};
    unsigned int terraintexturesizes[8]{};
    std::map<std::string, int> terraintexmap;

    // Outdoor arrays are sequential draw batches, each holding one bitmap size.
    static constexpr int outbuildTextureArrayCapacity = 64;
    std::array<OpenGLVertexBuffer<ShaderVertex>, outbuildTextureArrayCapacity> _outbuildBuffers;
    std::array<std::vector<ShaderVertex>, outbuildTextureArrayCapacity> _outbuildVertices;
    GLuint outbuildtextures[outbuildTextureArrayCapacity]{};
    unsigned int numoutbuildtexloaded[outbuildTextureArrayCapacity]{};
    unsigned int outbuildtexturewidths[outbuildTextureArrayCapacity]{};
    unsigned int outbuildtextureheights[outbuildTextureArrayCapacity]{};
    std::array<unsigned int, outbuildTextureArrayCapacity> _outbuildBuiltLayers{};
    std::map<std::string, int> outbuildtexmap;

    // indoors bsp shader
    // These are sequential draw batches, not simultaneously active shader samplers.
    static constexpr int bspTextureArrayCapacity = 32;
    std::array<OpenGLVertexBuffer<ShaderVertex>, bspTextureArrayCapacity> _bspBuffers;
    std::array<std::vector<ShaderVertex>, bspTextureArrayCapacity> _bspVertices;
    GLuint bsptextures[bspTextureArrayCapacity]{};
    unsigned int bsptexloaded[bspTextureArrayCapacity]{};
    unsigned int bsptexturewidths[bspTextureArrayCapacity]{};
    unsigned int bsptextureheights[bspTextureArrayCapacity]{};
    std::map<std::string, int> bsptexmap;

    // TODO(captainurist): reserve the buffers here, then adjust the flush checks to use reserved size?

    // line shader
    OpenGLVertexBuffer<LineVertex> _lineBuffer;
    std::vector<LineVertex> _lineVertices;

    // forced perspective shader
    OpenGLVertexBuffer<ForcePerVertex> _forcePerBuffer;
    std::vector<ForcePerVertex> _forcePerVertices;

    // two d shader
    OpenGLVertexBuffer<TwoDVertex> _twodBuffer;
    std::vector<TwoDVertex> _twodVertices;

    // text shader
    OpenGLVertexBuffer<TextVertex> _textBuffer;
    std::vector<TextVertex> _textVertices;
    GLuint _textTexture{};
    Sizei _textAtlasSize;

    // billboards shader
    OpenGLVertexBuffer<BillboardVertex> _billboardBuffer;
    std::vector<BillboardVertex> _billboardVertices;
    GLuint paltex2D{};

    // decal shader
    OpenGLVertexBuffer<DecalVertex> _decalBuffer;
    std::vector<DecalVertex> _decalVertices;

    FogUniforms fog;

    float gamma = 0;

    std::array<GraphicsImage *, 7> hd_water_tile_anim = {{}}; // Water animation textures.

    std::vector<GLuint> _texturesForDeletion;
};


