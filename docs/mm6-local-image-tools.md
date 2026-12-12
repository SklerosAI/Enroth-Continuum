# MM6 local image tools

How the trilogy's sprites and textures are re-rendered from their originals, on the SSD and on the Notre Dame CRC cluster.

## Scope and ownership

The owner authorizes nine neutral front samples on 2026-12-11: Minotaur, Death Knight and adult female barbarian,
once each in MFLUX, Draw Things and stable-diffusion.cpp. Claude reviews the three original sprite references,
authors the prompts and invokes local tools. The FLUX model performs the pixel rendering. Claude is not itself an
image diffusion model. This comparison uses real model inference rather than the rejected SVG and Pillow drawings.

The original-reference permission is explicit and limited to this private work. It does not authorize publishing
original sprites, detailed inventories, archives or generated comparison artifacts in this public repository.
Prompts and private evidence stay on the SSD. The older production pipeline used built-in OpenAI image generation
with Claude prompt authorship and review. These local samples do not change that historical attribution.

On the same day the owner chose the [reference edit](#reference-conditioned-edit) for all MM6, MM7 and MM8 art,
rendered without model tokens. It supersedes the image-service production. Every MM6 frame is rendered, reviewed by
Claude and, where it failed, re-rendered once. MM7 and MM8 are rendered with the earlier prompts apart from a few
failed frames, and are not reviewed. The [artwork state](mm6-campaign-status.md#artwork-state) owns the next step.
No render replaces an installed sprite or counts as animation acceptance before owner approval.
MM6 and MM7 iPad apps follow completed sprite integration in the [remaining-work plan](remaining-work-plan.md).

## Installed tools and storage

The SSD development root is `/Volumes/EnrothDev/Enroth-Continuum`. Relative paths below start there.

| Item | Location or version |
| --- | --- |
| Tool root | `tools/claude-local-images/` |
| Comparison root | `artifacts/mm6/local-flux-comparison-20261211/` |
| MFLUX | `mflux-venv/`, version 0.24.0, Apple MLX GPU |
| Draw Things CLI | `draw-things/draw-things-cli`, release `v26.1128.0`, local Metal backend |
| stable-diffusion.cpp | release source `826e78dbc6eff9e6f2b784c961bf3d4adf24bf15`, Metal build |
| Adapter and controller | `local_image_mcp.py`, `comparison-controller.py` in the tool root |
| Cache environment | `environment.json` in the tool root, paths only |
| Installation and build receipts | `installation.json`, `sdcpp-metal.json`, `logs/` in the tool root |
| Hugging Face model path receipt | `models-hf.json` in the tool root, written after downloads finish |
| Independent MFLUX readiness | `mflux-model.json` in the tool root |

All model weights, caches, isolated dependencies, sources and outputs live on the SSD. No global Python environment
or game installation is changed. The packaged stable-diffusion.cpp binary lists only CPU and Accelerate devices.
Use the verified Metal build named in `sdcpp-metal.json`, not the packaged binary under `sd-cpp/`.
If that receipt is absent, the Metal build is not verified. Its durable build script is `build-sdcpp-metal.py`.

The common model family is FLUX.2 Klein 4B. MFLUX uses the community Q4 conversion, Draw Things its Q6 conversion,
and stable-diffusion.cpp a Q4 GGUF transformer and Q4 Qwen3 text encoder. These are comparisons of local tool/model
conversions, not identical numerical implementations. Each subject uses the same saved prompt, seed, 512 by 768
canvas and four inference steps. Reference images inform Claude's text prompt. They are not direct image-to-image
inputs to these renderers. No cloud image API or renderer account is required.

## Reference-conditioned edit

The owner rates this method best of the local and production attempts on 2026-12-11. It feeds the original sprite
to FLUX.2 Klein as an image input rather than describing it in text. Text-only prompts let the model invent the
costume, weapon, palette and lighting, so all three text-only engines drift from the sprite. With the sprite as the
reference, the model keeps the design, pose, silhouette and palette and adds surface detail at four times the scale.

The renderer is MFLUX's `mflux-generate-flux2-edit` with the same cached Q4 FLUX.2 Klein 4B weights as the text
comparison, so no extra install or download is needed. The runner is `reference-edit-runner.py` in the tool root.
For each subject it does the following:

1. Composites the original RGBA front sprite onto flat grey `(120, 120, 120)`, Lanczos-scaled to fill 92% of the
   output canvas, centered. The result is `reference-edit/inputs/<subject>.png`.
2. Picks an output size that keeps the sprite's aspect at about four times its height, in multiples of 16.
   The samples use 1024×960 for the Minotaur, 672×1024 for the Death Knight and 480×1200 for the female barbarian.
3. Runs the edit under the shared `gpu-render.lock`, then writes a receipt beside the output.

```bash
mflux-generate-flux2-edit --model <models-hf.json mflux_model> --base-model flux2-klein-4b \
  --quantize 4 --compute-precision float16 --image-paths <prepared input> \
  --width <w> --height <h> --steps 4 --seed 610101 --prompt-file <prompt> --output <png> --make-conf
```

The environment comes from `environment.json` with `HF_HUB_OFFLINE=1`, so a render never reaches the network.
Each sample takes about two to five minutes on the owner's M2 and peaks near 5.4 GB of MLX memory.

Each prompt has three parts. It opens by telling the model to use the reference as the exact design and to re-render
it as a higher-detail version of the same late-1990s prerendered sprite, keeping pose, silhouette, proportions,
framing, palette, lighting and every costume and weapon element. A short subject paragraph follows, naming the parts
the model must keep. It closes with a flat grey background and no added, removed or redesigned elements, text,
floor, shadow or glow. When an output drifts in tone, state the reference's tonal range explicitly. The first Death
Knight came out light matte silver. The kept second render adds "dark gunmetal black-steel chrome with sharp white
highlights, deep blue reflections and pale cream-gold trim" and matches the original. The first try is kept as
`death-knight-v1`.

Artifacts live under `reference-edit/` in the comparison root: `inputs/`, `prompts/`, `outputs/` and `reports/`.
Completed subjects are skipped on a rerun, so move a receipt and output aside to render a revision. To render the
remaining subjects and rebuild the gallery from the repository:

```bash
python3 tools/dev-on-ssd.py -- \
  /Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/mflux-venv/bin/python -I \
  /Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/reference-edit-runner.py
```

Add `--gallery-only` to rebuild `comparison-4way.html` and `comparison-4way.png` without rendering. The gallery
shows the original sprite, the Codex production frame from the image service, the three text-only engines and the
reference edit for each subject. The runner hard-codes the four sample subjects and their production frame IDs.
The procedural pass below covers the rest of the inventory. The outputs are opaque on grey, so a game
sprite still needs its alpha mask, native palette and foot anchor restored by the existing encoder.

The rendering itself is local and uses no model tokens. Tokens are spent only when an agent writes subject
paragraphs or reviews outputs. The shared prompt shell can be reused unchanged, and a person can write the subject
paragraphs and review the gallery instead.

A fourth subject, the MM6 female druid `dru1sta0`, was added on 2026-12-11 across all three text engines and the
reference edit. The gallery's Codex production column shows Codex's earlier image-service frame for each subject.

## Procedural pass over every trilogy sprite and texture

The owner chose the reference edit for all MM6 art on 2026-12-11, run locally with no model tokens.
`mm6-sprite-batch.py` in the tool root reads the production inventory under
`artifacts/mm6/full-graphics-8up-2026-12-09/project/reports/inventory.json`. It takes every canonical sprite and
texture except the protected native UI frames, which must stay byte-original. The prompt is a fixed wrapper around
each asset's stored description and pose note, so nothing is authored per frame. Assets without a description get
the wrapper alone, and the original image carries the design.

The worker loads FLUX.2 Klein once through MFLUX's Python API and renders each asset under `gpu-render.lock`.
Sprites are cropped to their visible bounding box plus two native pixels. Each render is scaled into the 0.26 to
1.05 megapixel range the model handles well, then scaled to the inventory's 4x target. Three post-render steps
restore fidelity without another model call:

| Step | What it does |
|---|---|
| Native mask | The original sprite's alpha, scaled to the target and thresholded, decides which pixels are opaque. |
| Halo removal | Background-coloured pixels inside the mask that connect to the outside become transparent. These appear where the render drew a narrower shape than the original. |
| Colour match | Each channel's mean and spread inside the mask move toward the original's, so palettes do not drift. |

Textures are padded by a quarter tile of their own wrapped edges before rendering and cropped back, so detail stays
continuous across the tiling seam. Cutout textures keep their native transparent pixels. Effect sprites such as
projectiles, explosions, flames and spells get a plain 4x Lanczos upscale with no generation. In the pilot the model
drew a face into the dark centre of a fireball. Rerun with `--generative-effects` to opt them back in.

Outputs live under `artifacts/mm6/reference-edit-batch/` relative to the development root. `final/<id>.png` is the
4x RGBA result, `raw/` the unprocessed render and `receipts/<id>.json` the method, prompt, geometry and timing.
`progress.jsonl` has one line per finished asset and `run.log` the worker output. The worker refuses to start or
continue unless `/Volumes/EnrothDev` is mounted, and it stops when the image or the TB drive nears the 10 GiB free
floor. The owner removed the old 128 GB SSD budget on 2026-12-11. Prepared inputs are deleted after each render. All
caches use the SSD paths in `environment.json`.

```bash
# From the repository. Skips completed assets, so it is also the resume command.
python3 tools/dev-on-ssd.py -- \
  /Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/mflux-venv/bin/python -I \
  /Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/mm6-sprite-batch.py run
```

Other actions are `plan` for counts and `queue.json`, `refinish` to reapply the post-render steps to existing
renders, `sheet --family <name>` for an original-versus-result review sheet and `run --force --ids ...` to redo
selected assets. Textures show tiled 2x2 on a sheet so a broken seam is visible. Create
`reference-edit-batch/STOP` to finish the current asset and exit. Each asset takes about one to four minutes on the
M2, so a full pass takes several days of continuous GPU time. Keep the Mac awake and the SSD attached.

Small details can drift. The pilot bat lost its tiny red eyes and fangs, an MM6 guard's crossbow head thinned and a
warrior's shield lost its texture, so review each board before any result enters a game pack. Frame-to-frame animation consistency is not checked by the pass. The results are not yet
encoded into native archives, and no installed game art changes.

The pipeline scripts are tracked in `tools/art-reference-edit/`. The SSD tool root and the CRC bundles run copies
of them, so copy a changed script back to the SSD before its next run.

### MM7 and MM8 inventories

`mm-inventory.py mm7|mm8` writes an inventory in the MM6 schema to `artifacts/<game>/reference-edit-batch/project/`
with no model calls. It decodes `sprites.lod` and `bitmaps.lod` with exact index-0 transparency through `mm-lod.py`,
which matches the repository's `LodTool` pixel for pixel on spot checks. It reads `dsft.bin` and `dmonlist.bin` from
MM7's `Events.lod` and MM8's `EnglishT.lod`, unwrapping MM8's 96-byte language entry header, and resolves every
frame's eight views with the rules in `src/Engine/Graphics/Sprites.cpp`. So the review board groups creatures and
plays their clips. Glowing, transparent and self-lit frames that belong to no monster are marked as effects.

| Game | Sprites | Textures | Creature frames | Effects | Not decodable |
|---|---|---|---|---|---|
| MM7 | 9,286 | 1,167 | 7,710 | 331 | 4 swamp trees name the missing `pal940`, 1 blank |
| MM8 | 10,563 | 1,477 | 7,737 | 548 | 1 non-image bitmap |

Pass `--game mm7` or `--game mm8` to every `mm6-sprite-batch.py` action. Each game has its own output root, CRC
bundle and review board. MM7 and MM8 have no authored descriptions, so their prompts are the wrapper plus a pose
note taken from the monster state and view.

### Rendering on the Notre Dame CRC cluster

On 2026-12-11 the owner moved the render to CRC. The M2 needed about 8 days for MM6 alone. The Mac prepares and
finishes, and CRC only renders, so all post-processing stays in one place:

1. `mm6-sprite-batch.py export --game <g>` upscales effects locally, writes every prepared input with a
   `manifest.jsonl`, and writes `boards.json`. A board is one sprite family, split into parts of at most 40 frames, or
   up to ten textures.
2. `crc/crc-sync.sh up <g>` sends the bundle to `/groups/bsavoie2/tburton2/mm6-refedit/` (`bundle` for MM6,
   `bundle-mm7`, `bundle-mm8`). `crc/crc-setup.sh` built the shared venv with CUDA PyTorch, diffusers 0.43.0 and the
   `black-forest-labs/FLUX.2-klein-4B` weights there once.
3. `crc/crc-sync.sh submit <g>` submits `crc/mm6-array-cpu.sh`, one 16-core `long` queue task per board with
   `-tc 100`. `crc/render_worker.py` runs diffusers `Flux2KleinPipeline` with the same seed, 4 steps and the original
   image as reference, on CUDA when a card is visible and on CPU otherwise.
4. `crc/crc-collect.sh` runs detached on the Mac. Every ten minutes it pulls finished renders straight onto the SSD,
   runs `import` to apply the native mask, halo removal and colour match, and refreshes the game's review board. It
   waits rather than writing anywhere else while the SSD is unmounted.

The CRC front ends only resolve on the campus VPN, which the owner connects with `fe01-reconnect` in `~/.zshrc`.
On 16 cores of a Savoie lab node a sprite takes a median of 99 seconds and at most about 155 seconds, using 19 GB of
RAM. CPU was the owner's preference over the lab's H200 cards. The original sprites went to the owner's own group
space at the owner's direction.

### Review boards

`mm6-sprite-batch.py review --game <g>` copies the owner's MM6 review board code into
`artifacts/<g>/reference-edit-batch/review-project/` with a ledger of this pass's finished images. Approvals made
there are stored apart from the MM6 production review state. Open `review-project/gallery/Open Review Board.command`
for each game. The installed size after encoding is expected near 680 MB for MM6, extrapolated from the 476 MB that
4,105 encoded production frames take.

Each rebuilt board also carries two full-screen modes from `board/` in the tool root. **Quick review** shows one
pending subject at a time, playing every frame of a creature. A or the Approve button approves it. R opens a note
field, where Enter saves a written reason and 1 to 5 pick a common one. Either decision saves and moves to the next
pending subject. **Animation theatre** plays every clip of one creature together, original beside render, with the
same Approve and Redo. Its Hide approved switch, on by default, leaves out creatures the owner approved, including
ones whose frames changed afterwards, and a creature whose frames changed since a rejection shows as changed since the
decision. Redo requests reach the next re-render round with the owner's note as the correction. One decision covers
both the main frame and the animation set of a creature, so once either changes the whole request waits for the owner.

Owner decision of 2026-12-12: animation frames are plain upscales in all three games, because single-frame redraws
drift in design across a cycle. Each creature's main still keeps its redraw. The replaced redraws are kept in
`rerender/kept-animations-20261212/`.

Owner decision of 2026-12-12: plain upscales need no owner review. After a board rebuild and `build_catalog.py`,
`mm6-sprite-batch.py approve-upscales --game <g>` approves every unit made only of upscales, under its own actor. A
rejection the upscale settled lapses, and the creature's other units return to pending. Quick review then shows only
reference-edit renders.

Most monster frames serve two or three tiers through different palettes in all three games, and each frame was
rendered once in its first tier's palette. Owner decision of 2026-12-12: after the owner reviews the single renders,
Claude recolours approved frames into the other tiers' palettes without rendering. The art pack then has to choose a
replacement by frame and palette together.

### Contact-sheet review and re-render

Before owner review, Claude subagents compare every MM6 frame with its original on contact sheets of 16 side-by-side
pairs and write FAIL and WARN verdicts to `full-review/findings-NN.jsonl`. Each FAIL carries a `fix` sentence that
says what the original shows. The pilot sample is in `pilot-review/`. On 2026-12-11 this pass reviewed all 5,540
finished non-effect MM6 frames for about 2 percent of the weekly allowance. It failed 844 and warned on 687.
The most common faults were rear and side views of creatures turned to face the camera, lost eyes, glows and weapon
heads, death frames redrawn as whole creatures, and wrong dirt colours on terrain transition tiles.

Rear and side creature views now get a camera-angle sentence in their prompt, and rear views drop the front-facing
family description that caused the turn. `mm6-sprite-batch.py rerender --game mm6 --rerender` archives every
frame that needs another render in `rerender/queue.jsonl`, with its reasons and its own prompt. These are the FAIL
verdicts plus frames with no finished render. The command also writes `rerender-bundle/` with one CRC task per
frame. `crc-sync.sh up|submit mm6 rerender` uploads and submits it as `refedit-mm6-rr`.
`crc/crc-collect-rerender.sh mm6`, detached, imports the results over the earlier renders and refreshes the board.

Later rounds work for any game. `review-sheets.py --game <g> --round <r>` writes sheets of every finished frame
whose current image no earlier sheet recorded, to `claude-review-<r>/`, and its `index.json` stores the hash of each
reviewed image. Subagents follow `reviewer-prompt.md` and write one line per cell, passes included, with a `label`
saying what the original frame shows. A FAIL counts for `rerender` only while the image it judged is still current,
so each round re-renders exactly the frames its own review failed. A repeat attempt also gets a new seed, and the
label becomes the frame's description when it has none, as in MM7 and MM8. Technical images that a redraw cannot
match, such as particles on black, masks, light maps and flat or animated water tiles, are listed in
`rerender/upscale.txt` or flagged `"upscale": true` by the reviewer, and get the effects' plain 4x upscale instead.
`mm6-sprite-batch.py labels --game <g>` writes `frame-labels.jsonl`, one line per frame with its identity, view,
label and latest verdict, which is the starting point for later passes.
A frame gets at most three automatic redraws. A FAIL after that waits for the owner's review, and `rerender` reports
it as `left_for_owner`, while an owner's redo request still renders and an owner's approval of a frame's current
image overrides Claude's FAIL on it. `review-sheets.py --unlabelled` builds sheets for
frames whose image an earlier review saw without recording a label, which is how the MM6 frames passed by the first
review got theirs. `--ids <file>` builds sheets for a chosen set, such as the dying and dead frames of every
monster. `mm6-sprite-batch.py upscale --game <g> --ids <a,b,...>` replaces those frames with plain upscales. An
owner's redo request applies only while every frame of its set is unchanged, so a set that changed since the
rejection returns to the board for another look instead of being redrawn whole.
`rerender --warn` also sends frames whose latest verdict is WARN. Every round first copies the images it will
replace to `rerender/kept-<time>/`, and `restore --kept <dir> --ids <a,b,...>` puts chosen ones back.

MFLUX is a command-line tool on the SSD, so Claude Code, Codex and a person in a terminal can all run the runner or
the command above with shell access. Neither agent needs an account or connector for it. The MCP adapter in the tool
root is scoped to the finished nine-sample text comparison and does not expose the edit mode. Whoever renders must
take `gpu-render.lock`, as the runner does, because the M2 runs one render at a time.

## Resource policy

The owner's latest instruction on 2026-12-11 removes artificial memory caps and free-memory refusal thresholds for
this comparison: let a runnable render finish. Do not restore the earlier 25/40 percent memory stops or explicit
RAM/VRAM limits. The adapter observes memory without cancelling a render for pressure. It uses an exclusive
`gpu-render.lock` and renders serially. It does not terminate unrelated applications or alter macOS memory settings.

At least 10 GB of free disk on the SSD remains required. Use `tools/dev-on-ssd.py` from the repository for
setup and controller commands. Stop if the expected SSD is absent rather than writing an internal fallback.
This owner exception is specific to the local image comparison, not a change to unrelated capture or gameplay guards.

## Current state and safe resumption

The nine-sample comparison is complete. Private receipts
are the live authority. In the comparison root, `reports/<engine>-<subject>.json` records the native command,
process ID, status, elapsed time and output hash. Images are under `outputs/<engine>/<subject>.png`.
Claude's prompts are under `prompts/` and original observations under `reports/claude-original-observations.md`.
Author and render stream receipts prove actual Claude calls. A claim or process launch is not a completed image.
`comparison.html` provides the local gallery and `comparison.png` its static preview. The builder
`build-comparison.py` in the tool root reads completed receipts and preserves the rendered originals.
`reports/resume-checkpoint.json` is a saved handoff snapshot. Recheck per-sample receipts for newer progress.

At resumption, read the receipts before any dispatch. A running process may belong to another session.
The final stable-diffusion.cpp batch uses a saved queue under `reports/sdcpp-queue.json`. It waits for its model and
Metal-build receipts, then starts Claude and builds the gallery. `queue-final-batch.py` is durable in the tool root.
Do not start another third-tool batch while that queue is waiting or running. `comparison_status` includes its state.
The queue uses `caffeinate -i` to prevent idle system sleep only for this work's lifetime.
Other Claude app jobs can take the same GPU lock between samples. A pending tool call can therefore wait before
writing its per-sample receipt. Check its stream and the lock holder instead of assuming the absence of a receipt
means nothing is queued. The separate `reference-edit/` experiment shares this lock and keeps its own artifacts.
The original nine-sample comparison is complete. Use the saved gallery and receipts rather than starting another batch.
Do not launch a duplicate controller or remove receipts to repeat a completed sample. The adapter refuses a pair
that already has a receipt. Investigate a failed setup separately and preserve its evidence before any repair.
The initial `render-drawthings` session ran no render because safe mode disabled MCP. The corrected phase is
`render-drawthings-gpu`. Do not use `--safe-mode` for render sessions: it disables even this requested connection.
`--restricted` and `--strict-mcp-config` provide the intended scoped setup.

The private controller supports `render-drawthings`, `render-mflux` and `render-sdcpp`, one three-sample batch each.
Each phase is single-use and refuses to overwrite its stream log. Only start a missing phase after its dependencies
are ready and another session is not already doing it. For example, the third batch uses:

```bash
python3 tools/dev-on-ssd.py -- /opt/anaconda3/bin/python3 -B \
  /Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/comparison-controller.py render-sdcpp
```

The MFLUX phase needs `mflux-model.json`. The third phase needs both `models-hf.json` and `sdcpp-metal.json`.
The older combined `render` action is unnecessary when the separate phases run. Prompts are already authored.
Preserve them unchanged across engines. There are no visual retries, variants or animation sequences in this request.

## Use from Claude Desktop

Claude Code already has a project-specific stdio connection in the comparison root's `claude.mcp.json`.
Claude Desktop does not automatically inherit that file. A Desktop-compatible snippet is saved privately as
`claude-desktop-mcp.json` beside it. Add only its `local_images` entry to Desktop's local MCP configuration,
preserving existing entries, and reconnect or restart Desktop. No global Desktop configuration is edited by this setup.
Anthropic's [local MCP instructions](https://support.claude.com/en/articles/10949351-getting-started-with-local-mcp-servers-on-claude-desktop)
describe the Extensions or Developer settings for the installed Desktop version, checked 2026-12-11.
This local stdio server runs on the Mac with the SSD attached. It is not a hosted connector for the iPad app or website.

The scoped tools are `comparison_status`, `get_saved_prompt`, `render_mflux`, `render_drawthings` and `render_sdcpp`.
The first two only read this comparison's state and prompts. A Desktop chat does not need broad filesystem access
to retrieve the exact prompts. Paste this instruction after the local server connects:

> Continue the authorized nine-image local GPU comparison. First call comparison_status. Preserve completed
> images and leave running jobs alone. Use get_saved_prompt for each pending subject and submit its exact text
> unchanged to the matching renderer, one call at a time. No memory cap, extra variants, cloud image generation
> or wider production. Stop when the nine requested samples are accounted for. Report actual saved image paths
> and any failures. Do not claim an image exists from a launch alone.

## Source

- [SSD command wrapper](../tools/dev-on-ssd.py).
- Private tool root: installation receipts, pinned dependency list, model downloads, adapter and native build logs.
- [MFLUX](https://github.com/mflux-community/mflux), [Draw Things](https://github.com/drawthingsai/draw-things-community),
  [stable-diffusion.cpp Metal build](https://github.com/leejet/stable-diffusion.cpp/blob/826e78d/docs/build.md).

See also: [MM6 status](mm6-campaign-status.md), [HD rendering](mm6-hd-rendering.md), [source and privacy](source-and-privacy.md)
