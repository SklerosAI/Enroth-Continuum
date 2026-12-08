# MM6 HD rendering experiment

The isolated MM6 sprite and world-texture rendering experiment, its current boundaries and the later art pilot.

## Authorization and location

On 2026-12-08 the owner authorized MM6 rendering implementation on a branch from the main checkout.
The branch is `codex/mm6-hd-rendering`, based on `880caf765` on `codex/mm7`.
The registered worktree is `~/.codex/worktrees/mm6-hd-rendering/Enroth-Continuum`.
Use that checkout for implementation. Do not edit the continuing MM6 or MM7 worktree for this experiment.
The branch must remain unmerged until the sprite-generation work is finished and the owner authorizes integration.
Keep its branch and checkout through the pause. This is an explicit exception to routine round-end consolidation.

The owner subsequently instructed that MM7 work remain untouched. No further MM7 implementation or checks are
part of this round. Shared renderer and image interfaces are present in this branch because MM6 uses them,
but the new runtime selections are title-gated to MM6 and default to off. No MM8 implementation is authorized.
No installed app replacement, profile change, proprietary asset publication or save migration is part of this work.

## Runtime settings

The three independent settings are in `[graphics]` in the experiment's disposable MM6 profile:

```ini
[graphics]
mm6_compact_sprites=true
mm6_compress_world_textures=true
mm6_world_mipmaps=true
```

All three default to false. Restart after changing a setting. Do not edit the owner's ordinary profile to test them.
They can be compared independently when the art pilot resumes. Portraits, icons and UI retain the ordinary RGBA path.

Compact sprites keep native palette indices as a one-byte CPU image. GPU upload uses RG8, with one byte for the
index and one for transparency. Channel swizzling preserves the existing billboard shader inputs and independently
filtered mask. Palette lookup, animation directions, gameplay metadata and colours follow the existing data.
Pixel picking reads indices directly. An explicit mutable `rgba()` request still works, but allocates a compatibility
image in addition to the compact source. GPU texture release and recreation retain the CPU source.
The nominal GPU sprite payload is half RGBA8, and the ordinary compact CPU pixel payload is one quarter RGBA.
These ratios are not measurements of total process memory or frame rate.

World compression covers outdoor ground, outdoor buildings and indoor dungeon surface texture arrays.
It requests DXT5 only when desktop OpenGL advertises S3TC and base dimensions are block-aligned.
Unsupported or rejected allocations fall back to RGBA8. DXT5 is lossy and keeps an alpha channel.
The driver compresses on upload. There is no offline compressed-texture cache or faster-cold-load claim yet.
Mipmap filtering is independently selectable. No geometry, lighting rules, collision or map events are changed.

The existing native LOD asset path remains in use. This branch does not contain generated artwork or a new PNG
pack loader. A later pack must preserve logical sprite size, foot placement and world texture repetition while
increasing pixel resolution. Those integration details still need the art-pilot checks below.

## Verification boundaries

The isolated Release build includes the MM6 helper and test executables. The installed helper is not replaced.
Specialized hidden OpenGL checks use native artwork and disposable test state. They are renderer evidence, not an
owner playtest, a full campaign result or a generated-art performance result.

Native-art dungeon/outdoor hidden captures and the direct RG8 GPU storage check pass in the isolated experiment.
The paired dungeon entrance frames show reduced distant aliasing when mipmap filtering is enabled, with visibly
softer surfaces. This is not a generated-art upscale. HUD and portrait placement remain unchanged in the inspected
frames. Both baseline and optimized runs also report an inherited indoor texture-array capacity warning.
The entrance is not a complete dungeon surface audit. Resolve the array-capacity warning before full-pack acceptance.

Regular shared-code acceptance remains incomplete. An early cross-title round did not complete, and the owner
then paused MM7 work. Do not bypass `tools/test_policy.py` or relabel this as a passing shared regression round.
The normal MM7 baseline controls and affected-title regression checks become required before integration, once the
owner releases that boundary. Full suites belong to the later shared integration or final-candidate milestone.

Private build, capture, GPU and regression evidence lives under
`$ENROTH_ARTIFACT_ROOT/mm6/hd-rendering-2026-12-08/` on the mounted development SSD.
Read its receipts and logs to establish which checks actually passed. Keep screenshots, original archives,
generated artwork, asset inventories, profiles and detailed logs out of Git and this wiki.
The hidden capture admission is an exact disabled-test allowlist. The new GPU storage test is admitted only for MM6.

## Single ceiling texture test

The owner subsequently authorized one generative ceiling-material test, while leaving the full dungeon/sprite pilot
paused. One generated reconstruction was normalized to native and 4x dimensions and loaded in private data variants.
The 4x variant scales only the affected material's texture coordinates so that its physical repetition stays the same.
No map geometry, sprites, walls, floors, portraits, UI or installed game data are replaced by this test.

Matched hidden captures use the experimental renderer with mipmap filtering off. The generated ornament has cleaner
surfaces and fewer bright speckles, but distant moire remains. The native-size and 4x generated controls look similar
at the captured distance. Higher resolution and generated artwork alone do not establish a minification-aliasing fix.
This is a still-frame finding, not a moving-camera shimmer or performance benchmark.

Private generation prompts, original and normalized candidates, format validation and usage readings are under
`~/Desktop/Projects/mm6-ceiling-pilot/`. Its capture link resolves to the development SSD's
`$ENROTH_ARTIFACT_ROOT/mm6/ceiling-generative-2026-12-08/`. The comparison changes only pixels in the projected
ceiling area. The inspected wall, floor, HUD and portrait controls remain unchanged.
Keep these private derivatives and their inventories outside Git. The engine branch remains unmerged.

## Ceiling mipmap filtering comparison

A follow-up compares ten sampler profiles on the same generated ceiling material. Only its isolated texture array
changes filtering. World compression, camera, lighting and the remaining world/UI textures stay fixed.
The hidden checks read the actual sampler parameters back from the GPU and compare the unchanged scene controls.

In the inspected still frames, full isotropic mipmaps suppress strong moire but soften the ornament.
A level-2 cap keeps excessive aliasing. A level-4 cap permits more filtering but retains some distant patterning.
Anisotropic filtering preserves more ornament definition at the oblique viewing angle while allowing the full mip
chain to suppress distant aliasing. The preferred still-frame profile is 16x anisotropy with a small -0.25 LOD bias.
Moving-camera stability and frame-time cost remain unmeasured. A negative bias can bring aliasing back if pushed.

These are capture-only controls in the unmerged MM6 branch, not new installed or default graphics settings.
`MM6_CEILING_FILTER_CAPTURE` accepts `off`, `full`, `cap2`, `cap4`, `bias05`, `aniso4`, `aniso8`, `aniso16`,
`aniso16-bias025` and `aniso16-bias05`. Use it with the isolated generated-ceiling data, the existing exact
`MM6OffscreenFrame.DISABLED_MapCapture` offscreen filter and `MM6_HD_RENDERING_CAPTURE=sharp` so other surfaces
retain their previous filtering. The helper intentionally requires one matching isolated ceiling texture array.
The maximum LOD clamps sampling, not texture memory allocation. All captures still have a full generated mip chain.

Private frames and sampler readbacks are under
`$ENROTH_ARTIFACT_ROOT/mm6/ceiling-filter-2026-12-08/`. The local comparison gallery is
`~/Desktop/Projects/mm6-ceiling-pilot/preview/filters.html`. Reproduction scripts and image checks live beside the
previous ceiling experiment. All compared pixels outside the projected ceiling remain unchanged.
No further art generation, MM7/MM8 checks, app installation or engine merge accompanies this comparison.

References: [OpenGL LOD controls](https://docs.gl/gl4/glTexParameter) and
[Khronos anisotropic filtering specification](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_filter_anisotropic.txt).

## Paused generated-art pilot

The selected dungeon is **Silver Helm Outpost on the Misty Islands**, including every world texture and sprite
used inside it, walls, floors, ceilings, doors, decorations and the native actor animation families.
Portraits and UI are excluded. The planned output is generated 4x artwork with clear edges and readable contrast,
with all needed directions and animation states preserved. The single ceiling test above is the only generation exception.
The owner paused the pilot until other AI work stops so that its incremental usage can be measured.

Discard the earlier account-usage reading as a pilot baseline. At actual pilot start, record a fresh weekly meter,
UTC timestamp, window/reset identity and which other work is active. Record readings after inventory, generation,
cleanup, integration and final captures. Changes are account-wide percentage points, not task-exclusive tokens.
If another job runs or the weekly window resets, flag the interval instead of attributing its entire change here.
Record image calls, retries, accepted frames and any measured text-token figures separately in private evidence.

When authorized to resume:

1. Read this page, MM6 status, open questions and the branch's source and private receipts. Check `git worktree list`
   and the worktree's local changes before editing. Keep the installed mod and saves intact.
2. Confirm the SSD, shared development budget and memory floors. Use `tools/dev-on-ssd.py` and the existing locks.
3. Establish a fresh usage baseline and inventory the dungeon's actually referenced assets, including animated
   textures, decorations and all actor states and views. Keep the inventory local.
4. Generate coordinated materials and character references. Test temporal consistency before scaling the batch.
   Preserve native masks, palette intent, texture seams, UV scale, billboard footprints and corpse placement.
5. Integrate only this dungeon's pilot data in a separate private data root. Compare native and generated art at
   matched resolution, camera, simulation state, gamma and lighting, with the same engine settings.
6. Capture full hidden frames and inspect the world, HUD and portraits. Measure loading, CPU retained pixels,
   actual GPU formats/payload and frame times independently from PNG/LOD file size.
7. Run applicable guarded checks when the owner permits the shared-code controls. Keep the branch unmerged until
   the artwork and owner review are complete and integration is authorized.

## Source

The following paths refer to `codex/mm6-hd-rendering`, not an already integrated feature:

- `src/Application/GameConfig.h`, the three default-off graphics options.
- `src/Engine/AssetsManager.cpp`, the MM6-only compact sprite selection.
- `src/Engine/Graphics/Image.h` and `Image.cpp`, compact CPU storage, picking and compatibility view.
- `src/Engine/Graphics/ImageLoader.h` and `ImageLoader.cpp`, indexed sprite loading.
- `src/Engine/Resources/ResourceManager.h` and `ResourceManager.cpp`, native index decoding.
- `src/Engine/Graphics/Renderer/Renderer.h`, `Renderer.cpp`, `OpenGLRenderer.h` and `OpenGLRenderer.cpp`,
  indexed upload, fallback and world-array compression/filtering.
- `src/Engine/Graphics/Vis.cpp`, picking without RGBA expansion.
- `test/Bin/GameTest/GameTests_MM6HdRendering.cpp`, lifecycle and hidden GPU checks.
- `test/Bin/GameTest/GameTests_MM6MapSweep.cpp`, native-art comparison capture switch
  `MM6_HD_RENDERING_CAPTURE` with the existing exact-filter offscreen runner.

See also: [MM6 status](mm6-campaign-status.md), [MM6 media and UI](mm6-media-and-ui.md),
[Testing](testing.md), [Build and dev setup](build-and-dev-setup.md), [Source and privacy](source-and-privacy.md)
