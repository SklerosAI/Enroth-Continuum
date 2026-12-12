# MM6 HD rendering experiment

The MM6 sprite and world-texture experiment, the shared renderer integration and the optional artwork pack.

## Current engine and artwork decision

The owner's 2026-12-09 authorization supersedes the earlier MM6-only pause below. Verified renderer upgrades become
permanent core behavior for MM6, MM7 and MM8, with the original commits retained for reversibility. The isolated
renderer topic enables compact sprites, eligible world-texture compression, mipmaps and anisotropic filtering by
default. Its [graphics settings](../src/Application/GameConfig.h) remain independently configurable.

Generated artwork is a separate optional Atlas mod for each title, starting with MM6. The MM6 artwork switch defaults
to off. Enabling it selects a separate verified private data root and a session-only world-texture scale, retaining
the same MM6 save profile. Original UI, portraits and source archives remain unchanged. Disabling it selects original
artwork with the improved renderer. No full MM7 or MM8 generated-art pack or app installation is part of this stage.
See [mods and Atlas](mods-and-atlas.md) for pack validation and launch behavior.

The production sprite style remains the first faithful detail reconstruction rather than the ornate redesign.
Environmental artwork retains original colors, brightness, saturation, accent placement and motif layout.
The owner also permits distinct enemy rank recolors when multiple class levels share one sprite family. Reuse the
shared animation geometry and keep each rank's palette consistent across all directions and actions. Preserve native
rank differences and validate additional variants in the optional pack. This does not relax environmental color fidelity.

All remaining generation prompts, creative decisions and revisions belong to actual Claude Opus 5.5. Codex assigns
jobs, dispatches verified Claude prompts unchanged to the built-in image service, harvests SSD results and validates
them. Completed pilots retain their existing authorship. Shared priest, goblin and mage ranks are priority reuse
candidates when poses, directions and equipment match. Preserve per-rank gameplay, timing and scale metadata.
Check stored pixel dimensions, native frame scale, in-world height and foot anchors too. Verified size-only variants
can reuse generated artwork at their intended sizes. Similarity alone does not authorize automatic reuse.

On 2026-12-10 the owner explicitly approved sending generated-only reference images and text-only asset briefs to
Claude for this work. On December 11 the owner additionally permits the original neutral front sprites for the
Death Knight and female barbarian as Claude reference inputs for a one-time SVG and procedural-code drawing
comparison, with permission to write those private sample files. Other original game images, archives, palettes,
saves and credentials remain local. Neither exception authorizes public redistribution of original game data.

The owner then authorizes a nine-image local GPU comparison covering Minotaur, Death Knight and female barbarian,
one sample per title-independent rendering tool. Claude reviews the original front references and supplies the
prompts. MFLUX, Draw Things CLI and stable-diffusion.cpp perform the FLUX pixel rendering locally on the M2 GPU.
Models, isolated environments, caches and outputs live on the development SSD. Use compressed weights and serial
admission. The owner removes artificial memory caps and memory stop thresholds for this comparison on December 11.
The shared SSD budget and free-disk guard remain. [Local image tools](mm6-local-image-tools.md) owns setup and
Claude Desktop resumption. This is a bounded method comparison, with no pack replacement or full-production
resumption. The [artwork checkpoint](mm6-campaign-status.md#artwork-production-checkpoint) owns its current state.

The owner resumed sprite generation and updates on 2026-12-10 in groups of two or three sheets. Actual Claude
authors every new sprite prompt and revision. Generated outputs, prompt receipts, extraction and review artifacts
write directly to the development SSD. Save and inspect each group before dispatching the next. Raw coverage does
not grant game-use approval; the private review board still requires owner approval of the main image and complete
animation set before a creature enters a game-use pack.

The owner paused sprite and texture production again on 2026-12-10 after Claude reached its token limit.
Preserve the private SSD checkpoint and queued work. The owner briefly resumes the saved-render audit and its eight
high-priority retry items on December 11, then pauses again after the weekly token allowance is exhausted. The retries
remain the next intended artwork step, one image-generation call per item after local original-sprite comparison.
Clarify the expected rendering backend before more dispatch. Claude prompt authorship and review do not mean Claude
renders the image pixels. Current progress and private evidence pointers are on
[MM6 campaign status](mm6-campaign-status.md#artwork-production-checkpoint).

The sections below retain the earlier experiment's authorization and findings in their historical context.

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

## Paused moving-camera shimmer comparison

**Paused by the owner on 2026-12-08.** No moving-camera capture loop, video batch or new rendering heuristic has
been implemented or run. The last implementation checkpoint is `bf1e01ef3` on `codex/mm6-hd-rendering`.
Only this pause/resume documentation follows that checkpoint. The -0.25 bias preference above is still-frame only.
Do not resume capture, generation, builds or rendering implementation until the owner requests it.
No installation, merge or MM7/MM8 work is authorized by this plan.

### Next implementation step

Extend the existing exact-filter MM6 hidden capture harness with an explicitly requested motion mode.
Reuse the generated 4x ceiling data at `~/Desktop/Projects/mm6-ceiling-pilot/build/generated-512` and the existing
ceiling sampler profiles. Keep all code on `codex/mm6-hd-rendering` in its registered checkout.
Do not change the installed game or owner's profiles. Do not generate more artwork for this comparison.

Run every GL operation and camera-fixture update through `game.runGameRoutine`, on the graphics thread.
The normal world draw already derives the camera from the party pose, so no gameplay simulation is needed just to
move this test camera. Save the initial pose and timer state and restore them on exit. Keep actors, animation time,
lighting, gamma, compression, render resolution and the material fixed between profiles.
First render a short stationary repeat to check that time-dependent effects do not create false shimmer.

### Matched capture matrix

Use these primary profiles: full isotropic mipmaps, `aniso16` at zero bias, and `aniso16-bias025`.
Include `off` as an intentionally aliased reference. Do not repeat the whole static cap/bias matrix without a new
finding that justifies it. Read actual sampler parameters back from the GPU as in the existing static helper.

For each profile, capture the exact same two deterministic paths, initially 96 frames at a nominal 24 fps each:

- A slow lateral loop, approximately +/-24 world units along camera right, returning to the starting pose.
- A slow forward/back loop, approximately 0 to 96 world units along camera forward, returning to the starting pose.

Use smooth motion, fixed yaw/pitch and the same camera height initially. Confirm these small offsets stay within the
entrance corridor. If a path intersects geometry, reduce the amplitude consistently for every profile and record it.
A separate slow pan can follow only if translation leaves uncertainty. Native yaw quantization must be recorded so
its discrete steps are not misidentified as texture shimmer.

Export every frame's index, path, pose and projection information. Render one frame at a time to PNG, with the
window hidden and mouse ungrabbed. Do not accumulate the whole image sequence in RAM. Four profiles and two paths
are 768 frames before stationary controls and preview artifacts. Reserve their full SSD allocation before starting.
Use `tools/dev-on-ssd.py`, existing producer locks and resource guards. Run serially, wait for memory recovery when
needed, and do not lower the guards or terminate unrelated work to obtain resources.

Keep new PNG sequences, private metadata and videos beneath
`$ENROTH_ARTIFACT_ROOT/mm6/ceiling-motion-<run-date>/`. Preserve lossless originals and make synchronized preview
videos or a local player with frame stepping. Preview compression must not be treated as renderer shimmer.
If an encoder is unavailable, retain the sequences and provide a local frame player before adding dependencies.

### Shimmer assessment and pass criteria

Compare matched camera frames and inspect the ceiling's near, middle and distant regions at original resolution.
Check that HUD/portraits and other materials match across profiles at each identical pose. Changes across time in
the minimap or projected geometry are expected from camera motion and are not evidence of sampler differences.
Confirm the stationary control is stable and the requested movement actually changes the camera image.

Do not use raw frame-to-frame differences as a shimmer verdict. Genuine scene motion and sharper detail both raise
that number. If quantitative scoring is needed, export fixed world-space ceiling sample points and project them in
each frame, reject occlusions and borders, and assess high-frequency temporal residuals after motion compensation.
Pair any temporal score with retained spatial detail and visual review. A blurred image can score artificially well.
Label the score as a diagnostic proxy rather than a universal perceptual quality metric.

Prefer the -0.25 profile only if it preserves useful detail without materially worse sparkle or crawling than zero
bias on both paths. If zero bias is more stable with little detail loss, prefer zero bias. Record any uncertainty
instead of declaring the setting shimmer-free. Keep performance measurement separate from PNG encoding/readback
cost. Existing indoor texture-array capacity warnings still prevent whole-dungeon acceptance.

Stop and preserve evidence on an unexpected GL error, hidden-window failure, mismatched paths, new missing material,
resource refusal that does not recover, or changes to protected installed data. Do not widen this into other maps or
titles to work around a failure. Normal shared-code regression acceptance remains deferred under the MM7 pause.
Specialized capture checks do not replace it. Follow `tools/test_policy.py` when regular regression work is released.

### Filtering heuristic to evaluate

The conservative candidate is a full mip chain with trilinear filtering and hardware anisotropy, capped at the
supported device limit, starting at zero LOD bias. Hardware texture derivatives already estimate projected texel
footprints and viewing angle. A camera-distance-only rule misses UV density, surface orientation and resolution.
Avoid shallow universal mip caps, which restore aliasing when the surface becomes small on screen.

Allow a small negative bias only for materials that pass the motion/detail comparison. For very dense, high-contrast
ornaments, retain zero or a small positive bias if that is needed for temporal stability. Offline texture-frequency
and contrast measurements can help classify materials, but thresholds need validation on representative content.
If a later dynamic rule changes bias or detail levels, make transitions continuous and use hysteresis to avoid
threshold flicker. No adaptive shader, universal best setting or cross-game quality guarantee is established yet.

After the owner resumes: implement the bounded capture mode, build/lint the changed harness, run the matched matrix,
inspect the synchronized motion, record the result and show it in chat. Update this pause status and the earlier
still-frame preference only from actual evidence. Keep the branch unmerged and uninstalled afterward.

References: [Khronos anisotropic sampling](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_filter_anisotropic.txt)
and [GPU Gems filtering guidance](https://developer.nvidia.com/gpugems/gpugems/part-v-performance-and-practicalities/chapter-28-graphics-pipeline-performance).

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
