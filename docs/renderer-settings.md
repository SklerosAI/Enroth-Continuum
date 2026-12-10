# Renderer settings

How the OpenGL renderer stores sprites and world textures in MM6, MM7 and MM8, the settings that control it, its
fallbacks, and how a scaled replacement bitmap pack fits original map UVs.

## Settings

The renderer upgrades are core engine behavior and work with original artwork. Generated artwork is a separate,
optional per-title Atlas mod, beginning with MM6. Disabling that mod selects original assets while retaining the
improved renderer. Native game archives remain unchanged, and replacement archives stay in a separate private pack.

All five live in the `[graphics]` section and apply to every title. They take effect when textures are next created,
so restart after changing them.

| Key | Default | Effect |
|---|---|---|
| `compact_sprites` | `true` | Sprites keep their one-byte palette indices on the CPU and upload as two-channel RG8. |
| `compress_world_textures` | `true` | World arrays of 256x256 and larger use DXT5 on desktop OpenGL with S3TC. |
| `world_texture_mipmaps` | `true` | World arrays get a full mip chain and trilinear minification. |
| `world_texture_anisotropy` | `16` | Anisotropic filtering of mipmapped world arrays. Values clamp to 1 to 16. |
| `world_texture_scale` | `1` | Resolution multiple of a complete replacement world bitmap pack. 1, 2, 4 or 8, anything else reads as 1. |

World arrays are the texture arrays for outdoor terrain, outdoor models and indoor faces. The world-array controls
do not compress, mipmap or apply `world_texture_scale` to UI images or sprites.

The earlier `mm6_compact_sprites`, `mm6_compress_world_textures` and `mm6_world_mipmaps` keys existed only in
disposable experiment profiles. Nothing reads them now.

## Legacy opt-out profile

This reproduces the renderer before these settings became shared defaults: RGBA sprites and uncompressed world arrays
with linear minification, no mip chain and no anisotropy.

```ini
[graphics]
compact_sprites = false
compress_world_textures = false
world_texture_mipmaps = false
world_texture_anisotropy = 1
world_texture_scale = 1
```

`applyLegacyRendererSettings` in [WorldTextureStateForTest.h](../test/Bin/GameTest/WorldTextureStateForTest.h) sets the
same values. The MM6 `MapCapture` test uses it as its baseline unless `MM6_HD_RENDERING_CAPTURE` is set. With that
variable the capture uses the defaults, anisotropy included, and `sharp` turns mipmaps off.

## Compact sprites

Sprite decoding is the same in all three titles: index 0 is transparent and the billboard shader applies the
palette. A compact sprite stores index and mask in RG8 with per-component swizzles `R, 0, 0, G`, so the shader sees
the same `(index, 0, 0, mask)` an RGBA sprite gives. The four `GL_TEXTURE_SWIZZLE_R/G/B/A` parameters are core in
desktop GL 3.3 and GLES 3.0. `GL_TEXTURE_SWIZZLE_RGBA` is desktop only and is not used.

Upload sets unpack alignment 1 for the odd-width rows and restores the caller's value. Pixel picking reads the retained
indices. Releasing the GPU texture recreates it from them. Asking for `rgba()` builds and keeps an RGBA copy, which
then takes precedence. Renderers without RG8 support expand to RGBA through `Renderer::CreateIndexedTexture`.

## World texture arrays

`OpenGLRenderer::buildWorldTextureArray` builds each array in this order:

1. Allocate DXT5 storage when `compress_world_textures` is on, the context is desktop OpenGL with
   `GL_EXT_texture_compression_s3tc`, and both sides are at least 256 and multiples of 4. Native bitmaps of 128 and
   smaller therefore stay lossless. Otherwise allocate RGBA8.
2. Upload every layer with unpack alignment 4. If a compressed allocation or upload fails, upload again as RGBA8.
3. Set linear filtering, then generate mipmaps if enabled. A compressed array whose generation fails is redefined as
   RGBA8 from the same source layers and generated again, so no pixels are lost.
4. Only after a successful generation does the minification filter become `GL_LINEAR_MIPMAP_LINEAR`. If generation
   still fails the array keeps its base level, gets `GL_TEXTURE_MAX_LEVEL` 0 and linear filtering, and the renderer logs
   a warning and counts the fallback. No array ever samples an incomplete chain.
5. Set anisotropy to `min(world_texture_anisotropy, device maximum)` on a mipmapped array and 1 otherwise.

Rebuilding restores the base/max-level limits before generation, including after an earlier linear fallback.
If an uncompressed allocation or upload also fails, the world draw reports an error instead of continuing with
an invalid array.

Allocation, upload and generation call the raw GLAD entry points and read `glGetError` directly. The debug
post-callback would otherwise consume the errors the fallbacks depend on.

Desktop OpenGL can generate mipmaps of compressed textures, though a driver may refuse. GLES 3 restricts mipmap
generation to color-renderable formats, which compressed formats are not, and S3TC is desktop only here, so GLES always
gets RGBA8 arrays. The LOD bias is never set. It stays at its default of zero, and GLES has no texture LOD bias
parameter.

Startup probes the extension list once on desktop OpenGL and GLES. `GL_EXT_texture_filter_anisotropic` or
`GL_ARB_texture_filter_anisotropic` enables anisotropy, with the limit read from `GL_MAX_TEXTURE_MAX_ANISOTROPY`. The
generated GLAD headers are core only, so the S3TC and anisotropy tokens are numeric constants in
[OpenGLRenderer.cpp](../src/Engine/Graphics/Renderer/OpenGLRenderer.cpp).

Outdoor model arrays group bitmaps by width and height. Every title has up to 64 sequential draw batches. A size
with 256 assigned layers continues in another array. These batches share one sampler, so their count is independent
of simultaneous texture units. Runtime texture changes resolve through the outdoor map and rebuild an affected
array before drawing a newly assigned bitmap. Animated water retains array zero, layer zero. Exhausting every batch
reports an error instead of substituting water for the material.

## Terrain shorelines

Terrain land layers carry a binary alpha. A transparent texel shows the tile's liquid, water or, in MM8, lava or tar.
Bitmap decoding gives each transparent texel the average color of its opaque neighbors, or black when it has none.
Mipmap levels average those colors into the land. A distant shore texel then has partial coverage and a darkened
color, and the old `a == 0` test draws it as solid land with no liquid.

With `world_texture_mipmaps` on, land layers that contain transparency are uploaded premultiplied. Every filtered texel
is then exactly `land * coverage`, and the terrain shader composites it over the liquid frame that the tile's
attributes select. Texels with alpha 1 or 0 render as before. Liquid frames and opaque layers upload unchanged. With
mipmaps off, land stays straight alpha and the shader keeps the hard `a == 0` replacement, which is the legacy look.
The CPU bitmaps are never modified.

## Scaled replacement packs

Map UVs of indoor faces and outdoor models are in texels of the original bitmaps. The model and indoor shaders divide
them by the logical size, the array size over `world_texture_scale`. A complete pack at four times the native size,
with the original map files unchanged, therefore repeats, scrolls and swirls at the original world scale. The same
logical size applies to door texture alignment in
[Indoor.cpp](../src/Engine/Graphics/Indoor.cpp) and to the indoor and outdoor sky.

Outdoor terrain UVs are normalized per tile and need no scale. MM6's mixed-size terrain arrays and expanded dungeon
batches keep working because every size gets its own array.

The scale is global. A pack is complete only when every world bitmap a map uses, including `wtrtyl`, the hardware
water frames where a title has them, and the sky, is the scale times its native size. An array whose size does not
divide by the scale logs a warning and repeats at the wrong world scale. The existing partial MM6 pilots scale the UVs
of individual materials in the capture test instead and keep `world_texture_scale` at 1.

## GPU verification and timing

The three hidden-GL world-state tests listed below also check a synthetic black, white, dark-color and transparent
bitmap array through the real upload path. They read back base pixels and mip levels in the legacy RGBA8 profile
and the new profile, including DXT5 when the desktop driver supports it. Opaque black must remain black;
transparent white RGB may remain white only with zero alpha. The checks restore pixel-store state and use separate
scratch textures.

Set `ENROTH_RENDERER_BENCHMARK=1` together with a validated `ENROTH_RENDERER_STATE_CAPTURE` output path to enable
timing in those tests. Each title runs an outdoor and an indoor scene with the same native artwork, camera, paused
simulation, 640 by 480 target and UI. The legacy profile disables compact sprites, compression and mipmaps and uses
anisotropy 1. The new profile uses the defaults above with zero LOD bias. Both keep world texture scale 1.

Timing uses desktop OpenGL `GL_TIME_ELAPSED` queries, with separate CPU submission and synchronized wall times.
After an initial warmup, eight rounds alternate profile order; each block rebuilds storage, warms 24 frames and
measures 96 frames. `glFinish` serializes each frame. CSV samples and device/settings records are written outside
the measured interval. These are static, serialized GPU workload measurements, not interactive frame rates or
benchmarks of the original Windows executables. Asset files and timing artifacts stay private.

## Source

- [WorldTextureArray.h](../src/Engine/Graphics/Renderer/WorldTextureArray.h): outdoor array selection and layer capacity.
- [WorldTextureSettings.h](../src/Engine/Graphics/Renderer/WorldTextureSettings.h): validation, compression,
  anisotropy, logical-size and premultiply rules, unit tested in
  [WorldTextureSettings_ut.cpp](../src/Engine/Graphics/Renderer/Tests/WorldTextureSettings_ut.cpp).
- [OpenGLRenderer.cpp](../src/Engine/Graphics/Renderer/OpenGLRenderer.cpp): `CreateIndexedTexture`,
  `buildWorldTextureArray` and the extension probe in `Initialize`.
- [glterrain.frag](../resources/shaders/glterrain.frag), [gloutbuild.frag](../resources/shaders/gloutbuild.frag) and
  [glbspshader.frag](../resources/shaders/glbspshader.frag).
- [GameTests_MM6MapSweep.cpp](../test/Bin/GameTest/GameTests_MM6MapSweep.cpp): isolated terrain-edge, all-outdoor-material
  and runtime-retexture GPU regressions.
- [GameConfig.h](../src/Application/GameConfig.h): the `graphics` entries.
- [WorldTextureStateForTest.h](../test/Bin/GameTest/WorldTextureStateForTest.h): the CPU checks the `MM6HdRendering`,
  `MM7Rendering` and `MM8Rendering` suites run headless, and the hidden-GL checks of exact sampler and storage state
  that `MM6HdRendering.DISABLED_RealGpuWorldTextureState`, `MM7Rendering.DISABLED_RealGpuIndexedAndWorldTextureState`
  and `MM8Rendering.DISABLED_RealGpuIndexedAndWorldTextureState` run. See [Testing](testing.md#hidden-frame-captures).
- [RendererBenchmarkForTest.h](../test/Bin/GameTest/RendererBenchmarkForTest.h) and
  [RendererBitmapIntegrityForTest.h](../test/Bin/GameTest/RendererBitmapIntegrityForTest.h): optional GPU timing and
  bitmap readback checks in those hidden-GL tests.
- [Khronos anisotropic-filtering specification](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_filter_anisotropic.txt)
  and [GLES 3.2 reference](https://www.khronos.org/assets/uploads/developers/presentations/opengles32-quick-reference-card.pdf):
  supported sampler parameters and portable per-component swizzles.

See also: [Engine architecture](engine-architecture.md), [Testing](testing.md),
[MM6 travel and maps](mm6-travel-and-maps.md), [MM8 architecture](mm8-architecture.md)
