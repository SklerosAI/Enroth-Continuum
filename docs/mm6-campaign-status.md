# MM6 campaign status

Installed campaign and renderer evidence through 2026-12-10, with the December 11 artwork checkpoint and local GPU comparison.

## Summary

The [remaining-work plan](remaining-work-plan.md#mm6-remaining-order) owns the proposed next slices.
The December 7 roadmap update was planning only. The owner separately resumed renderer review, repairs and
replacement on December 10.

MM6 is installed from test-consolidation source `7863bd8f1`, including the prior owner repairs. The published
`ECv0.2.0` alpha tag remains at `7859346b0`. This is not a campaign-complete claim. Atlas offers **Play MM6**, **Play MM7** and **Playtest MM8**,
with owner-local original artwork on each card. The app, helpers, game data, profiles and active diagnostics are local.

The initial exact-tag installation passed its bounded release acceptance on 2026-12-06. The owner then resumed the
MM6 repair round below. Original save, backup and profile-marker payloads remain unchanged after native acceptance
against a fresh verified external snapshot. Superseded installed and staged app bundles are removed. Development caches stay on the SSD.
Development is paused for owner play. See [releases](releases.md). Older installed-build records below are historical.

An end-to-end playthrough remains **NO-GO**. In source the B1 to B9 crash paths are closed, all 99 player spells are
admitted and every required system has input-driven coverage. The fresh C0 to C9 chain and first-map gate pass.
Broader ordinary interaction, heard media and the owner's full visible working gate remain open. The verdict and its
conditions are on [playthrough go/no-go](mm6-playthrough-go-no-go.md).

The owner's delivery order puts MM6 working second, after MM7 working (closed 2026-11-11). "Working" means a separate
MM6 runtime and profile support New Game or Load, visible play, travel and main campaign progression through an ending
with durable saves, while MM7 keeps working. Headless tests alone never close that gate.

## December 10 grouped test replacement

The installed `MM6` helper is source `7863bd8f1`, retaining the improved core renderer with generated artwork off.
Opus 5.5 consolidates tests while preserving the distinct contracts. MM6 removes 23 repeated New Game setups.
The final matrix passes 1,321 unit, 675 MM6 and 824 MM7 cases, plus every enabled conditional check.
Whole-file static analysis, fresh hidden GPU checks and copied-save checks pass. All four static findings are fixed.
Original saves and settings are unchanged, and superseded bundles are removed. Visual testing remains owner-deferred.
[Testing](testing.md#consolidated-coverage) owns the retained-contract map.
[Releases](releases.md#december-10-grouped-test-replacement) records installed identity and preservation checks.

## December 10 headless renderer installation

The earlier December 10 renderer replacement used source `96cf08e84`. It included this week's shared core renderer with
compact palette sprites, eligible world-texture compression, mipmaps and anisotropic filtering. Original artwork
is selected and generated artwork is off. The repair closes terrain-edge decal bounds, outdoor texture batch
exhaustion and outdoor retexture cache ownership. Claude Opus 5.5 contributed GPU regressions and a final review
with no blocking findings.

The full guarded default/enabled matrix, explicit hidden GPU checks, all map-entry frames, repeated GPU profile
rebuilds and headless copied-owner save checks pass. The signed installed executables match the tested build's
code images, allowing only signing metadata and payload differences. Original profiles and saves remain unchanged;
MM8's helper is preserved byte-for-byte. Superseded and duplicate staged app bundles are removed.

The owner requested **headless checks only** and will do visual testing later. No new visible gameplay,
physical-input, native save/quit/relaunch, heard-media or long-campaign acceptance is claimed. Details are in
[releases](releases.md#december-10-renderer-playtest-replacement).

## Graphics and artwork

The owner separately authorized [MM6 HD rendering work](mm6-hd-rendering.md) on 2026-12-08 and later released the
shared renderer integration. The continuing `codex/mm7` source contains the renderer and default-off MM6 artwork
selector through history-preserving merge `3d73e9d5e`. The original experiment checkouts remain retained.
Generated artwork is a separate private pack. The paused artwork-production round makes no native-archive, profile or
save changes. The separate December 10 renderer installation is recorded above and preserves the campaign
acceptance boundary.

### Artwork production checkpoint

**Paused again by the owner on 2026-12-11 after the weekly token allowance is exhausted.** The next intended artwork
step is the audit's eight high-priority retry items, one image-generation call per item, checked against the original
sprites locally. One bat retry candidate is rendered and saved separately. No retry replaces a current frame.
Preserve completed Claude prompt receipts and the incomplete authoring state. Resume only on a later owner instruction.

The owner expected Claude to render the images. Clarify the rendering backend before further dispatch: in the
existing pipeline, Claude Opus 5.5 authors prompts and reviews generated-only references, while Codex dispatches
the actual pixel rendering to the built-in OpenAI image service. Claude authorship is not a Claude image backend.
Outside the explicitly authorized comparisons below, original sprite pixels remain local.
New candidates require review before replacing existing frames or entering
a game-use pack. All rendered outputs are saved directly on the development SSD.

Separately, the owner authorizes a one-time Claude drawing comparison on December 11: a neutral front Death Knight
and female barbarian, each drawn as SVG and as independent procedural code. The owner explicitly permits sending
those two original front sprite references to Claude and writing the private sample files. This is not a new image
model or a production restart. No generated image service or game-use replacement is part of the comparison.
Claude Opus 5.5 reads both originals and writes all four drawing sources. Local SVG and Pillow rendering succeeds.
The owner rejects the Death Knight comparison's cartoon-like quality as unsuitable for the sprite pack. Retain the
samples as a method comparison, with no production adoption or further experiments. Private sources and previews
are under `reports/claude-svg-code-native-front-samples-20261211-r2/` in the production project.

### Local GPU comparison

The owner subsequently authorizes nine local GPU FLUX samples: one Minotaur, Death Knight and female barbarian per
tool. The SSD holds isolated MFLUX, Draw Things CLI and stable-diffusion.cpp installations. Claude authors the prompts
after original-sprite review and invokes scoped local rendering tools. Compressed FLUX.2 Klein 4B weights target the
owner's M2 with 16 GB unified memory. The owner explicitly removes artificial memory caps and memory stop thresholds
for this comparison. GPU work stays serial and retains the shared SSD budget and free-disk guard. Model downloads and
sample outputs stay on the SSD, with receipts under `artifacts/mm6/local-flux-comparison-20261211/` relative to the
development root. This bounded comparison does not resume full production or replace game-use art.

On December 11, all nine requested images complete, three per tool. Claude authors the prompts after reviewing the
original front sprites and invokes each renderer once per subject. Saved receipts match the same prompt hash and
seed across engines. The source-built stable-diffusion.cpp detects `MTL0` as the Apple M2, and all native render
processes exit successfully. Models and installed tools remain on the SSD for later use.
The comparison root holds `comparison.html`, `comparison.png`, per-engine outputs and `reports/final-validation.json`.
A separate Claude reference-edit experiment conditions MFLUX's FLUX.2 Klein edit mode directly on each original
sprite. It is complete for the same three subjects and the owner rates it best of all attempts, including the
production image-service frames. Its receipts are under `reference-edit/` and `comparison-4way.html` compares every
method. It is not part of the nine samples and does not resume production or replace game-use art.
[Local image tools](mm6-local-image-tools.md#reference-conditioned-edit) records the exact method.
On 2026-12-11 the owner chose this method for all MM6 art. A token-free procedural pass over every canonical MM6
sprite and texture runs locally under `artifacts/mm6/reference-edit-batch/`. Its outputs are review candidates,
not a game pack. [Local image tools](mm6-local-image-tools.md#procedural-pass-over-every-mm6-sprite-and-texture)
records how to resume, stop and review it.
The packaged stable-diffusion.cpp binary exposes CPU devices only and is not used for GPU rendering.
Check live receipts before continuing. The original comparison is complete and should not be relaunched.
[Local image tools](mm6-local-image-tools.md) records versions, paths,
Claude Desktop connection steps, resource policy and the exact resumption procedure.

### Production queue retained through the comparison

The audit checkpoints and retry candidates are under `reports/claude-all-render-audit-20261211T182218Z/` and
`reports/high-priority-retries-20261211/` relative to the private production project below. The audit covers current
sprite and texture contact sheets, with selected full-resolution checks. Its final historical comparison and
consolidated report remain incomplete. Native comparisons can correct provisional audit findings.
The audit's priority is frame-to-frame animation consistency, including anatomy, silhouette, equipment, colors,
lighting, scale and foot anchors across a creature's full sequence. A pleasing neutral pose alone does not close
those findings. Preserve the audit's frequent saved checkpoints and actual retry receipts for the next Claude session.

The latest requested round covers 16 held sprite fixes and 68 previously ungenerated texture sheets:

| Requested work | Saved or provisionally closed | Remaining |
| --- | --- | --- |
| Texture sheets | 11 saved | 57 unrendered |
| Held sprite frames | 2 fixes passed review and were harvested | 14 fixes still held |

Saved texture sheets are raw candidates, not accepted artwork. Remaining review includes original color coverage,
motif and layout fidelity, transparency, pose, silhouette and common animation scale. Passing frames are retained
byte-for-byte when selected corrections are harvested. Owner approval of the main image and complete animation set
still precedes game use. The full pack remains incomplete and uninstalled.

Across the broader active world-art queue, 536 of 772 sheets have raw generation, covering 4,069 of 5,871 canonical
world images. The unrendered queue contains 179 sprite sheets and 57 texture sheets. Those 179 sprite sheets are a
separate backlog from the paused request to finish the held fixes and remaining textures.

The canonical private production project is on the SSD:

```text
/Volumes/EnrothDev/Enroth-Continuum/artifacts/mm6/full-graphics-8up-2026-12-09/project
```

Relative to that root, read these files in order. Detailed asset identifiers, prompts, inventories and findings stay
there, outside public Git:

1. `PAUSED.md`, then `reports/owner-pause-fixes-and-textures-20261210.json`, for the exact pause and ready next jobs.
2. `reports/fixes-and-68-textures-20261210.json`, for the bounded requested scope.
3. `reports/progress.json`, `reports/generation-ledger.jsonl` and the matching claims/model receipts, for live state.
4. The relevant `reports/correction-atlases/` and `reports/claude-parallel/` receipts, for unresolved QA.

### Resume in a new session

At the pause, the main checkout is `/Users/tburton2/Desktop/Repos/Enroth-Continuum` on `codex/mm7`. Recheck the branch
and working tree before work. Use the current [agent workflow](agent-workflow.md) and leave active Claude MM6 worktrees alone.
Read the checkpoint above, [open questions](open-questions.md#mm6-media-and-ui) and the
[artwork ownership and approval rules](mm6-hd-rendering.md#current-engine-and-artwork-decision).

The initial repository/storage checks start no model or game jobs:

```bash
git status --short
git worktree list
python3 tools/dev-on-ssd.py --status
```

If the SSD or expected project is unavailable, stop without creating an internal fallback. The durable private
runners are in the project's `scripts/` folder. Several import `/private/tmp/mm6-pack-production.py`, and the
correction/QA runners also use `/private/tmp/mm6-correction-atlas.py` or `/private/tmp/mm6-color-metrics.py`.
Matching durable copies exist under `scripts/` at this checkpoint. Do not rely on scratch surviving a restart.
Before restoring missing scratch aliases, compare and preserve any differing copies.

Only after the owner resumes:

1. Run private runners through `tools/dev-on-ssd.py` and keep the resource and shared-budget guards intact.
   Wait for preparation commands to finish successfully before starting dependent authoring or generation.
   A yielded command session can still be waiting for memory admission.
2. Compare claims, raw images, the latest ledger entries and exact Claude model receipts before dispatch. A claim
   alone is not evidence of a completed render. A tool timeout is not evidence that a render failed.
3. Review the final saved texture group named by the checkpoint before repeating any request. The next ready
   texture group and two ready correction prompts are recorded there. Two further correction specifications still
   need Claude authorship. Do not confuse prepared specifications with verified prompts or rendered sheets.
4. Continue the 14 held fixes and 57 unrendered textures in groups of two or three sheets. Retain actual Claude
   authorship and dispatch its verified prompts unchanged. Keep generated images, receipts and extraction on SSD.
   Unprepared textures require local native-contact inspection and text-only descriptions first. Preserve original
   color statistics and motif positions. A `needs_semantic_review` job is not ready to render.
5. Validate active cells and harvest only passing corrections. Inspect exact runtime alpha-cutoff previews and
   original color/geometry facts. Preserve completed cells and immutable predecessors. Do not hide matte, pose or
   color failures behind raw coverage totals or apply automatic new family aliases.
6. Refresh the local gallery with `gallery/build_catalog.py` when needed. Its catalog is a derived snapshot and can
   lag the ledger. This local refresh is not generation or owner approval.

Documentation and artwork bookkeeping do not trigger gameplay suites. A later runtime or pack-integration change
must follow [the regression policy](testing.md#required-regression-cadence) and its applicable capture/save gates.
No installation, app replacement or save migration is part of this paused artwork request.

## December 6 owner repair installation

The installed `ca9c4464a` replacement repairs the native horseshoe identity, the lower hand and sleeve layering of
two-handed weapons, and the Arena Master's topic. Horseshoes work through character-body and portrait input.
The separate MM6 and MM7 horseshoe options are enabled by default and offer 2 through 10 skill points. Turning an
option off gives the original immediate 2 points. A confirmed choice consumes one shoe. Cancel or Escape keeps it.
See [horseshoe controls](mods-and-atlas.md#horseshoe-skill-point-choice-mm6-and-mm7).

The native MM6 Arena accepts each difficulty, uses MM6 opponents and awards, refuses manual saves during a fight,
and preserves completed rank counters through ordinary save continuation. The native one-day refill resets the fight without
resetting those counters. The folded second arm and sleeve draw in front of a two-handed weapon or lone spear.
See [Arena events](mm6-events.md), [save ownership](mm6-save-format.md) and [paperdoll layers](mm6-media-and-ui.md).

Guarded unit and MM6/MM7 checks, focused counterfactual checks, fresh-process Arena save continuation and inspected
hidden captures pass. Mechanical replacement and duplicate-app cleanup pass. All three installed Atlas launches
pass with the SSD unmounted. Native MM6/MM7 body use, selected rewards, once-only consumption, quicksave, normal
quit and fresh-process reload pass using copied profiles. The installed Atlas shows both options enabled by default.
All three recorded launches finalize with complete engine diagnostics and video disabled. Owner INI payloads are
unchanged, and ordinary log and recording-pointer changes are reviewed. Development is paused for owner play.
These checks do not close ordinary full-campaign or heard-media acceptance.

## Installed Fortune's Turn controls

MM6 and MM7 now have separate live **Monster loot** and **Chests & other loot** checkboxes, including garbage
and similar non-monster sources. The installed compact skull/chest grid replaces the large labelled panel. Each setting
persists independently, with explanatory hover text.
See [the controls](mods-and-atlas.md#independent-in-game-checkboxes-mm6-and-mm7) and the installation record below.

## Bookshelf Fortune source follow-up

Fortune's Turn now captures native randomized bookshelf rewards through mouse and keyboard interaction. The native
book pool and developer-area mixed-item shelves retain their four-use limits, and rerolls spend no additional uses.
Shelf items retain native MM6 item backing.
The launch flag and Chests & other loot switch are required independently of the monster switch. Fixed quest shelves
keep their ordinary route. See [Fortune's Turn](mods-and-atlas.md#fortunes-turn).

Focused headless input checks cover the native book choices, Take/Escape, the four-use limit, disabled controls,
full inventories, inactive event-recipient selection and RNG order, blocked quicksave during the popup and
accepted-book/shelf-state normal Save/Load menus.
These changes are included in the current playtest build. The checks do not replace campaign or physical-input acceptance.

## Arcomage and Minotaur source follow-up

The native championship adds inherited Arcomage to all 21 taverns and unlocks the one-time Magister reward chest
at A Lonely Knight in New Sorpigal. Its optional v7 `ARCO` owner preserves venue wins and the claim. Atlas references
the existing MM7 minigame art/sound installation. See [the trilogy ring collection](arcomage-three-rings.md).

MM6 mastery display now uses native skill availability: every learnable native skill can reach Master, with the
original teacher conditions preserved and no Grandmaster rows. New Minotaurs start with +2 Endurance relative to
Cleric; existing saved attributes remain unchanged. Both selectable bodies retain the four-person party,
Cleric HP/SP progression and intentional helmet, boot and shield restrictions. Native Merchant and Repair Master
training is covered through each promotion tier. Sword and Dagger are also learnable through ordinary vendors
at all three Minotaur-Cleric tiers, with native Master trainer prerequisites and unchanged creation choices.
These source changes do not close ordinary owner acceptance.

## Installed owner repairs

The owner reports armor hiding the forearm, incorrect creation-stat colors, an unexpected bonus-point pool and a
save refusal on 2026-11-27. The installed repair restores the complete arm under armor sleeves and compares
creation colors with MM6 class baselines. Alchemy products and returned bottles now carry native records through
menu Save and Load. Reverting each repair reproduces its focused failure, including the save-menu refusal.
The original executable confirms a shared starting pool of 50, including refunds when lowering stats below class
baselines. A smaller configurable pool remains a separate mod preference.

Two optional vanilla MM8 Minotaur appearances are selectable in the existing four-person MM6 party when Atlas can
read the canonical MM8 archive. Their distinct identities, portrait/body art and menu save/load have focused coverage.
The optional Minotaur Cleric mod adds Minotaur, Priest and Lord, using Cleric rules with Axe and Cleric spell points.
Body armor is allowed, while helmets, boots and shields are prohibited. Both appearances retain native MM6 voice
fallbacks. Native Cleric promotion quests preserve the custom family. MM6 keeps its Master ceiling. See
[media and UI](mm6-media-and-ui.md#portraits-and-voice) and [Minotaur Cleric](minotaur-cleric.md).

The owner reports that the MM6 Minotaur presentation looks better than MM7. Merchant and Repair access through
Master follow the hybrid rules in both games. MM7 uses its revised racial profile. New MM6 Minotaurs receive the
implemented +2 starting Endurance, while saved attributes remain unchanged.
See [class bonuses](minotaur-cleric.md#mm6-and-mm7-class-bonuses).

Shared-core controls, fresh-process class/appearance durability and the protected replacement transaction pass.
The owner's exact unsaved inventory at the earlier refusal is not available. A copied existing autosave accepts
ordinary starting equipment and saves, without changing original files. This does not establish that every
possible save refusal is resolved.

## Historical installed candidate

`6e779e1dd` was the earlier frozen MM6 and MM7 candidate, installed 2026-11-26. Its fresh-process C0 to C9 chain
passed. The full MM6 suite, unit tests, first-map gate and the MM7 default suite passed on `8bf46bef1`, whose
helpers are byte-identical.
`6e779e1dd` adds only campaign tests and native-event documentation. Its unit checks and affected helper callers
also pass. The signed Atlas candidate with both helpers was installed on 2026-11-26 with the owner's app closed,
and every MM6 and MM7 save, setting and recording file stayed byte-identical. What remains is the owner's first Atlas
launch of MM6 and the owner's visible play, the M5 row.

The final chain found two things on the way. Map-placed monsters had entered maps friendly, so hitting one before it
moved cost 50 reputation, fixed to MM6.exe 0x408F80. The C4 and C7 tests then needed to act more like a player: click
a corpse that other corpses hide from Space, hand both Temple of Baa keys to one character, and step on the Oracle's
plate before each visit.

## Later source checkpoint

The circus, collectible buyers, held-item Telekinesis, deeply negative Raise Dead and Resurrection, distant
Starburst, Stun movement, Feeblemind armor and Seer counter checks are added. Both rescue-cell routes now open the
keyed door by input and walk onto the authored plate. Their original quest and reward assertions remain. These
lanes change tests and documentation, with their own full MM6 and MM7 control results.

`8b860dc2a` adds seven compatible buffs cast through the spellbook in one session, retaining the all-99 learning
sweep and focused regressions. `ddba49b22` then preserves v7 generated NPC identity and gameplay RNG owners through
staged replay, keeps legacy v7 admission, and adds real in-flight projectile Save/Load coverage. Its 27 focused MM6
cases, six MM7 controls, all 1,140 unit checks without skips, style and scoped clang-tidy pass. Separate replay
negatives reproduce the NPC and RNG failures. Projectile state already survived, and its ordinary continuation
check requires native damage bounds rather than equal rolls after helpers advance different AI frames.

## Final installed candidate

The December 4 whole-app delivery `c18a5a9ff` rebuilds MM6 at accepted source `b3c1528de`, whose runtime,
resource, test, launcher, build and third-party source objects are identical to the previous `e824e1bae` helper.
The owner repairs described below are retained. Full unit and regular MM6 shipping checks plus enabled Minotaur
controls pass. Embedded provenance, signatures and protected owner state are verified. No campaign milestone is
closed by MM8's opening playtest; MM6 owner play remains separate.

### Previous December 2 owner-repair package

The Release build from `e824e1bae`, compiled as `ECv0.1.1-902-ge824e1bae`, is installed on 2026-12-02. It restores house-exit
farewells and closing-door sound, native chest deposits across pages, pointer-based inventory swaps and walking
under hanging decorations. A held opening Space press cannot immediately loot the newly opened chest.
Trap and fall damage values are unchanged.

The Controls screen exposes **Key bindings**, with **Fly Up** and **Fly Down** on **Page 2**. Scroll flight works
with a zero-mana reader and remapped keys. Ordinary spell flight keeps its mana requirements.

Unit checks, focused MM6 interaction and equipment sweeps, and MM7 shared-core controls pass. A copied existing
autosave passes ordinary save/reload with its character and inventory identity retained. The installed helper also
loads that copy visibly and accepts a flight-key remap that persists in the copy's settings. Hidden before/after
scroll-flight captures retain the complete HUD and portraits without overlap or placeholders.

Protected original profile and recording contents match the verified external snapshot. Superseded app and stage
bundles are removed. MM7 and MM8 helper bundles and their build records retain their bytes. Historical campaign-chain
evidence remains separate from this replacement. Heard media, interaction latency under normal play and extended
owner acceptance remain open.

## Historical November 30 compact controls replacement

Release `b6c2c3044`, compiled as `ECv0.1.1-889-gb6c2c3044`, is installed on 2026-11-30 with the approved compact
Fortune's Turn controls. The bottom-left grid has a skull and X for monster loot above a chest and X for chests and
other rewards. Tooltips and separate persisted preferences remain. MM8 functionality is unchanged.

The two title-specific control cases and three required MM7 shared controls pass headlessly without skips,
including all four toggle combinations and compact glyph/X geometry. Seven distinct copied MM7 saves load
consistently through staging and the installed helper. Installed MM6 startup/title refusal and MM8 RAM-only
startup/title/profile safeguards pass. Full campaign, all-systems and unit suites are not repeated.

All 125 protected files retain their bytes, metadata and inventory. A fresh verified safety snapshot remains outside
Git. The signed helpers and native MM6 dragon icon pass. Superseded app and stage bundles are removed, with no
backup app retained. See [MM7's installation record](mm7-status.md#final-installed-candidate). Ordinary Mac acceptance
remains open.

## Historical November 30 labelled controls replacement

Release `245088ff9`, compiled as `ECv0.1.1-886-g245088ff9`, is installed on 2026-11-30 with the independent live
Fortune's Turn controls for MM6 and MM7. Focused headless checks pass all four combinations, visible text and font
bounds, independent preference persistence and chest eligibility/pickup safeguards. The 18 MM6 loot/control cases,
12 MM7 cases, two configuration round trips and three required shared controls pass without skips. Full campaign
and all-systems suites are not repeated for this control change.

All 124 protected files remain unchanged, with a fresh verified safety snapshot outside Git. Seven distinct copied
MM7 saves load consistently through staging and the installed helper. Installed MM6 startup/title refusal and MM8
preview startup/profile safeguards pass. The native MM6 dragon icon remains. All superseded app and stage bundles
are removed. See [MM7's installation record](mm7-status.md#final-installed-candidate). Ordinary graphical acceptance remains open.

## Historical November 30 MM8 preview replacement

The common Release helpers are frozen at `3cf2dd2b4`, compiled as `ECv0.1.1-881-g3cf2dd2b4`, and installed on
2026-11-30 with MM6, the MM7 native AI fixes and an unsaved MM8 session preview. Native MM6 behavior and the
approved turn-based Fear enhancement remain intact. All 656 default cases, 44 enabled AI/loot controls, 44 canonical
first-map children and four separate Minotaur save writer/reader children pass. Fresh C0–C9 and genuine C6-to-C9
resume also pass with earlier checkpoints unchanged. The full MM7 matrix, three MM7 campaign routes, 1,293 unit
checks and 97 MM8 cases pass; see [MM7 status](mm7-status.md#final-installed-candidate).

Seven distinct copied MM7 saves pass admission and matching staged/installed helper loads. Installed MM6 startup
and title refusal pass. All 123 protected files retain bytes, metadata and inventory, with verified safety snapshots
outside Git. The native MM6 dragon icon remains. All superseded app bundles and duplicate stages are removed.
The checks are headless; ordinary Mac input, heard media and extended graphical play remain open.

## Historical November 29 enemy AI replacement

The common Release helpers are frozen at `f0349739d`, compiled as `ECv0.1.1-843-gf0349739d`, and installed on
2026-11-29. They replace `8873fa3cb`. The native enemy audit compares all 173 shipped variants and exercises each
in real-time and turn-based decisions. It corrects ground-distance acquisition and activation, party targeting,
friendly attack selection, flying pursuit height, retaliation flags, stationary flee dispatch and short flee timing.
Attack distance preserves the original integer-square-root rounding. Native monster statistics remain unchanged.
See [combat and monsters](mm6-combat-and-monsters.md#hostility) for the exact rules and the approved turn-based Fear enhancement.

The exact candidate passes 656 default MM6 cases with eight expected optional-mod skips, plus 44 enabled AI/loot
controls without skips. All 44 canonical first-map children, four separate Minotaur save writers/readers, fresh
C0–C9 and genuine C6-to-C9 resume pass. Earlier checkpoint files remain unchanged. Unit and MM7 controls pass,
see [MM7 status](mm7-status.md#final-installed-candidate). The full suite also verifies the loading probe's cleanup,
uninterrupted-rest and random-ambush controls, and Goblinwatch's actual vault-door transition.

Both signed title helpers and Atlas match staging. Seven distinct copied MM7 saves pass admission and matching
staged/installed helper loads. Installed MM6 passes scratch startup and wrong-title rejection. All 123 protected
files retain bytes, metadata and inventory, with a fresh verified save/settings snapshot outside Git. The native
MM6 dragon icon is preserved. The superseded app and duplicate stage are removed. Owner retesting, heard media
and extended graphical play remain open.

## Historical November 28 chest and loading replacement

The common Release helpers are frozen at `8873fa3cb`, compiled as `ECv0.1.1-839-g8873fa3cb`, and installed on
2026-11-28. They replace `37fad26b5`. Chest inspection commits identification and repair state to the native
owner, so later mouse and gold pickup remain valid. Space takes one item and Control+Space takes all through
that same ownership path. Save-menu previews fit the native frame. Fullscreen loading uses the native casting,
fireball and impact poses. The MM6 helper uses the owned native dragon icon. Green goblins retain native statistics
and now flee only below 40 percent health under the native turn-based morale rule, with Fear handled separately.

At this exact candidate, 44 affected MM6 tests pass with optional loot mods off and again with them enabled.
A copied existing MM6 save loads and resaves through the real menus. Six hidden menu images and nine native
loading-progress images are reviewed. All 44 first-map children, four separate Minotaur save writer/reader
children, fresh C0–C9 and genuine C6-to-C9 resume pass. Earlier checkpoint files remain unchanged by the resumed run.
Unit and MM7 controls pass, see [MM7 status](mm7-status.md#final-installed-candidate). The earlier full MM6 and equipment
catalogue baseline below is historical, rather than a repeated full matrix on this repair candidate.

Both signed title helpers and Atlas match staging. Seven distinct copied MM7 saves pass admission and matching
staged/installed helper loads. Installed MM6 passes scratch startup and wrong-title rejection. All 123 protected
files retain their bytes, metadata and inventory, with a fresh verified save/settings snapshot outside Git.
The superseded app and duplicate stage are removed. Owner play on the preceding build identified these defects.
Owner retesting of this replacement, heard audio and extended campaign play remain open.

## Historical November 28 equipment replacement

The common Release helpers are frozen at `37fad26b5`, compiled as `ECv0.1.1-835-g37fad26b5`, and installed on
2026-11-28. They replace `8301cfe93` and include compatible MM8 equipment models, a fixed body/equipment fit and
learnable Sword/Dagger for all three Minotaur-Cleric tiers. Starting Axe/Body, nine creation choices, 50 shared
points, native Master prerequisites, HP/SP and experience progression remain unchanged.

The exact candidate passes 635 default MM6 cases with eight expected optional-mod skips and all 643 enabled-mod
cases without skips. Nine skill audits, two developed-play audits and the equipment audit pass. All 44 first-map
children, four separate Minotaur save writers/readers, fresh C0–C9 and genuine C6-to-C9 resume pass. Four isolated
combat diagnostics also pass. Unit and MM7 results are on [MM7 status](mm7-status.md#final-installed-candidate).

Hidden rendering covers 1,370 equipment cases and both bodies, with reviewed portraits and character-screen
contexts. New Sword/Dagger combinations and changed screens were inspected; unchanged panels match the reviewed
baseline exactly. This is a finite catalogue and representative combinations, not every possible equipment set.
The private gallery is refreshed. The MM7 native underwater-suit renderer remains outside that catalogue review.

Both signed title helpers and Atlas match staging. Seven distinct copied MM7 saves pass admission and matching
staged/installed helper loads. The installed MM6 helper passes scratch startup and wrong-title rejection; its
save/load evidence comes from the input-driven tests above. All 122 protected files are unchanged, with a verified
save/settings snapshot outside Git. Superseded app and duplicate stage bundles are removed. Ordinary input,
heard audio, owner visual acceptance and extended campaign play remain open.

## Historical trilogy-ring replacement

The common Release helpers are frozen at `8301cfe93`, compiled as `ECv0.1.1-831-g8301cfe93`, and installed on
2026-11-28. The native championship, trilogy equipment projection, MM6 Master-only skill display and +2 starting
Minotaur Endurance are included. The shared pool remains 50, and existing saved attributes are unchanged.

On this exact candidate, all 51 focused MM6 cases pass. Four fresh-process children cover both the original Minotaur
save path and v7 ARCO wins, claim and equipped effects. Full unit/MM7 controls, copied-save checks and matching
installed/staged helpers also pass; [MM7 status](mm7-status.md#final-installed-candidate) owns their counts.
The installed MM6 helper passes scratch-only headless startup and wrong-title rejection. All 122 protected files
are unchanged, and a verified safety snapshot is retained outside Git. Superseded app/stage bundles are removed.
These headless results do not close ordinary owner interaction, audio or campaign acceptance.

## Historical November 28 Minotaur replacement

The common Release helpers are frozen at `c17764f79`, compiled as `ECv0.1.1-623-gc17764f79` and installed on
2026-11-28. This replacement delivers MM7's Minotaur race/class follow-ups. MM6 keeps its earlier appearance,
class names, native Cleric-based Repair/Merchant availability and Master ceiling. The +2 MM6 starting Endurance
addition remains planned. Its ordinary four-person party and 50-point creation pool remain.

All 32 selected MM6 creation, character-screen and Minotaur promotion controls pass. The installed MM6 helper passes
scratch-profile headless startup with borrowed art and wrong-title refusal. The earlier full suite and campaign
evidence remains recorded below. [MM7 status](mm7-status.md#final-installed-candidate) owns the current shared checks.
All 122 protected files retain bytes, metadata and inventory, and a verified external safety snapshot remains.
The superseded app and duplicate stage are removed. Ordinary installed-game acceptance remains open.

## Historical November 27 installed candidate

The common Release runtime is frozen at `8803edfa2`, compiled as `ECv0.1.1-616-g8803edfa2` and installed on
2026-11-27. Both helpers have matching source build records. It replaces `0c6f95bab` and includes the owner repairs
and optional MM6/MM7 Minotaur Cleric family. Both games read borrowed MM8 assets in place from the canonical installation.
The class mod is off by default. MM7 also requires Private mods.

The repair source passes 61 native MM6 creation, character-screen, promotion and menu-save controls, all three
new class checks, and a fresh C0–C9 campaign chain. The two custom appearances/classes also pass a separate
fresh-process load and resave pair. Full MM7 controls and all 1,144 unit checks pass, see
[MM7 status](mm7-status.md#final-installed-candidate). These checks do not close ordinary graphical play acceptance.

The installed MM6 helper passes scratch-profile headless startup with borrowed art and wrong-title rejection.
Signed installed files match staging. All 121 protected files retain their bytes, metadata and inventory, and a
fresh verified safety snapshot remains outside Git. The superseded installed bundle and both duplicate stages
are removed. Later documentation commits do not relabel these frozen helpers.

## Historical November 26 installed candidate

The common Release runtime is frozen at `0c6f95bab`, with both helper build records and the compiled version label
`ECv0.1.1-599-g0c6f95bab` refreshed. It includes the MM7 session panel and the later MM6 lanes above. Its signed
Atlas bundle is now installed, replacing the historical `6e779e1dd` artifact. Exact bundle identity and deep strict
signatures pass. The installed MM6 helper passes bounded headless startup and wrong-title rejection. The protected
save and settings inventory remains unchanged, with a fresh verified safety copy retained outside Git. See
[MM7 status](mm7-status.md#final-installed-candidate) for the shared installation receipt and its limits.

| Final common gate | Result |
|---|---|
| Unit checks | 1,140 pass without skips |
| Default MM6 GameTest | 616 pass without skips. Disabled cases are separate |
| First-map gate | All required children pass |
| MM6 campaign | Fresh C0–C9 and resumed C7–C9 pass with the corrected C7 fixture |
| Legacy v7 runtime | An old v7 checkpoint without NPC/RNG sections loads through the existing C2 menu reader, continues and saves paired v7 |
| MM7 controls | Full default/enabled matrix and baseline save/campaign durability pass, see [MM7 status](mm7-status.md#final-installed-candidate) |

The original frozen GameTest passes C0–C6, then fails to select a sleeping key carrier in C7. The test-only
`4cb8f3c89` correction uses inventory input to put each code scroll on the cursor and the real wait UI to wake the
party. Original quest, key, reward and HP assertions remain. Fresh and resumed chains pass on that behavior.
The committed file differs from the validated draft only in two comments. Later validation builds and docs commits
are recorded separately and do not change or relabel the frozen production helpers. This is a fixture correction,
not a runtime repair.

Legacy admission and continuation use an immutable older test checkpoint copied into a disposable marked profile.
The new save has the required generated-NPC and gameplay-RNG pair. The original profile is unchanged and the copy
is removed. This proves bounded compatibility, not recovery of owners absent from the older save.

## What a player can do today

Every item below has input-driven game tests against the owner's real MM6 data. Suites named `...Headless` and
`DISABLED_` cases run in fresh processes through the gate runners.

- **New Game.** Party creation by input (portraits, voices, names, classes, skills, attributes) and production New
  Game into New Sorpigal. `MM6PartyCreationHeadless.*`, `MM6ZCreationHeadless.*`, `MM6NewGameHeadless.*`.
- **HUD and books.** MM6 HUD, character screen and paperdoll, spellbook, quest, autonotes, map and calendar books,
  awards. `MM6Hud.*`, `MM6BooksHeadless.*`, `MM6CharacterScreenHeadless.*`.
- **Houses.** Every New Sorpigal house kind opens with its MM6 layout. House exits respect their quest bits.
  `MM6Houses.*`, `MM6HouseExit.*`.
- **Shops.** Buy, sell, identify, repair and special stock. A character who can't act is refused, and so is a
  zero-value item. `MM6Houses.WeaponShop*`, `MM6Houses.GeneralStore*`.
- **Services.** Temple heal and donate, training, spell and skill guilds with membership, expert and master teachers,
  bank deposit and withdraw, tavern rent, fill packs, drink and tip, the town hall Bounty Hunt. One `MM6Houses` test
  per service. A throne room jails a party with reputation -1000 or worse, `MM6Jail.*`.
- **NPCs.** Street NPC talk with weekday, news and Join topics, Beg, Threat and Bribe, hiring two followers, house
  NPC topics, hiring house residents with Join. `MM6NpcDialogue.*`, `MM6StreetNpcs.*`, `MM6Hirelings.*`,
  `MM6Nicolai.*`.
- **Combat.** Melee, bows (Percival arrows explode), weapon enchantments, slaying and the Force stun, monster
  missiles, spells and special attacks, trap and event damage, turn-based mode, potions, rest and wait. Skill bonuses
  from MM6.exe's routine, artifact and relic effects, MM6 monster families, MM6.exe's monster hostility steps and the
  encounter spawner. `MM6Melee.*`, `MM6Bow.*`, `MM6WeaponEnchants.*`, `MM6MonsterSpells.*`, `MM6MonsterAi.*`,
  `MM6TurnBased.*`, `MM6Potion.*`, `MM6Rest.*`, `MM6CombatHeadless.*`, `MM6SkillBonus.*`, `MM6ArtifactEffects.*`,
  `MM6MonsterFamilies.*`, `MM6Encounters.*`.
- **Spells.** All 99 player spells cast with MM6.exe's effects, Town Portal and Lloyd's Beacon through MM6's own books,
  Enchant Item and Golden Touch through the item screen. `MM6PlayerSpells.*`, `MM6ElementalSpells.*`,
  `MM6SpiritMindBodySpells.*`, `MM6LightDarkSpells.*`, `MM6TravelSpells.*`, `MM6Beacons.*`.
- **Quests.** The main quest through chain C0 to C9, both promotions of all six classes, and the side quests off the
  chain's route. `MM6Promotions.*`, `MM6SideQuests*.*`.
- **Death.** A party that dies in a dungeon or outdoors wakes in New Sorpigal by MM6 rules. `MM6PartyDeath.*`.
- **Dungeons.** Goblinwatch (d01), the Abandoned Temple (d02) and Gharik's Forge (d18): doors, switches, chests, traps
  and wall plates. `MM6Dungeons.*`, `MM6WallPlate.*`, `MM6Chest*`.
- **Travel.** Walking off a map edge, dungeon doors and back, stable and boat routes including the price-fixing quest,
  map state kept across a return, map timers that count while the party is away. `MM6MapTravel.*`, `MM6Transport.*`,
  `MM6MapVisit.*`.
- **Save and load.** Save on any map in the EC6 container, autosave on map change, quick save, in-game Load and load
  in a fresh process, with artifacts, relics and specially enchanted items carried or worn, beacons and the last Town
  Portal town. Saving works in turn-based mode and with an item in hand, and slots show a thumbnail. `MM6InGameSave.*`,
  `MM6InGameLoad.*`, `MM6SaveAnywhereHeadless.*`, `MM6AutosaveHeadless.*`, `MM6ItemSaveHeadless.*`,
  `MM6SaveStates.*`, `MM6SaveThumbnails.*`.
- **Finale.** The hive is won with the ritual and lost on the scripted failure paths. `MM6Finale.*`.
- **Mods.** Fortune's Turn, chest reroll and All Artifacts, each an Atlas option. `MM6FortunesTurn.*`,
  `MM6ChestReroll.*`, `MM6AllArtifacts.*`.

Learning, scrolls and wands use MM6 rules. `MM6ItemUse.AllSpellbooksAreLearnedInOneSession` learns all 99 books through
input on one party without restarting between books. Every regular player spell is admitted. The authoritative
admission list is [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h).

Rules come from the original `MM6.exe` in the data folder through `mm6::Executable`, see
[MM6 executable rules](mm6-executable-rules.md). Source support does not establish installed or visible acceptance.

## How it is verified

| Method | What it proves | Where |
| --- | --- | --- |
| Game tests | Input-driven scenarios against the real data, observed through tapes. Each fix is reverted once to see its test fail. | `GameTests_MM6*.cpp`, `--gtest_filter='MM6*'` |
| Unit tests | Parsers, rule tables, save codecs. Data-backed cases read the install named by `OPENENROTH_MM6_PATH` and skip without it. | `MM6*_ut.cpp`, `test/Testing/Unit/MM6TestData.*` |
| MM7 controls | A shared-code change keeps MM7 working | `Prs.Pr2354`, `Prs.Pr2956`, `Issues.Issue840` plus the MM7 tests on the same path |
| First-map gate | New Game, save, fresh-process load, autosave, quick save and buffs across processes, each child in its own temporary profile | `tools/run_mm6_firstmap_gate.py` |
| Sweeps | Every MM6 map loads and runs its on-load events with actors. Monster combat on main-quest maps. | `tools/run_mm6_map_sweep.py`, `tools/run_mm6_combat_sweep.py` |
| Campaign chain | Each chapter loads the previous chapter's save in a fresh process | `tools/run_mm7_campaign_chain.py --title mm6` |
| Hidden captures | Before and after frames of each gameplay lane, rendered offscreen and inspected whole | temporary `MM6OffscreenFrame.DISABLED_*` tests, PNGs in the ignored `local-game-data/mm6/` |
| Owner playtests | Visible play of the installed helper | 2026-11-15 short playtest, 2026-11-17 playtest and tour, 2026-11-23 session (spellbook crash) |

The last map sweep on record loaded all 67 MM6 maps and ran every phase on all 26 main-quest maps without a crash.
The recorded combat sweep runs all 67 maps without a throw at `5d268fe07`. Map-entry hostility also has the focused
`MM6Dungeons.HittingAnUnawareMonsterCostsNoReputation` regression.
`check_tidy` needs clang-tidy 22, which the owner's Mac lacks, so MM6 lanes run `check_style` only.

## Working-gate rows

| Row | What closes it | State |
| --- | --- | --- |
| M1 | Production New Game, Save, fresh-process Load | Done (first-map gate) |
| M2 | Live travel, Save on any map, fresh-process Load restoring chests, dead monsters and doors on active and parked maps | Done headless |
| M3 | Party death and respawn, in-game Load, autosave and quick save | Done headless |
| M4 | Main-quest chain from New Game to the finale with fresh-process checkpoints | Passes with the test-only C7 correction, see [final candidate](#final-installed-candidate). |
| M5 | Owner sessions: the first hours, travel and a dungeon, chain checkpoints and the ending | Partial, New Sorpigal playtests only. Waits for [go/no-go](mm6-playthrough-go-no-go.md). |
| M6 | Sibling MM6 helper, separate profile, MM7 untouched | Done. Installed `3cf2dd2b4` uses `Profiles/MM6-Atlas`. Protected files are unchanged. |
| M7 | MM7 stays working after every shared-core merge | Continuous |
| M8 | Player-blocking defects from M1 to M7 fixed | B1 to B9 fixes are installed. See [go/no-go blockers](mm6-playthrough-go-no-go.md#blockers). |

## Campaign chain

The main quest spans 26 maps plus `global.evt`. The chain splits it into chapters C0 to C9. Each chapter is a
`MM6CampaignChain.DISABLED_ChapterN` game test that loads the previous chapter's `saveNNN.ec6` in a fresh process,
plays its part by input and writes the next save. Fixtures are named per chapter: C1's party strength and teleports
in front of doors, crystals and exits.

| Chapter | Content | State |
| --- | --- | --- |
| C0 | New Game and the opening | Merged |
| C1 | Councils A and C, stable pricing, a chest pickup | Merged |
| C2 | Council B | Merged |
| C3 | Councils D and E | Merged |
| C4 | Council F and the traitor | Merged |
| C5 | Oracle admission and the t6 crystal | Merged |
| C6 | The three castle crystals (Alamos, Darkmoor, Kriegspire) and the Oracle hand-in | Merged |
| C7 | The Tomb of VARN and the Control Cube | Merged, see below |
| C8 | The Control Center's blasters and the NPC 12 release, through the room chain between houses 168, 553 and 554 | Merged, see below |
| C9 | The hive: the sanctum key, the Demon Queen, the reactor, the exit obelisk and the winning ending | Merged, see below |

The chapter helpers live in [MM6CampaignChain.h](../test/Bin/GameTest/MM6CampaignChain.h). Private event traces for
each chapter stay in the ignored `local-game-data/private-wiki/mm6/`.

### C7 route

C7 passes on the real C6 save after fresh-process C0 to C6, with C1's party strength and named positioning fixtures.

- Starts on `outc2`. The party steps on the Oracle's floor plate (event 2) and waits for door 2 to clear before
  approaching her. Face event 3, NPC 8, topic 76: award 33, quest bit
  166, bits 162 to 165 cleared. Out through event 50.
- `outb3` event 90 leads into `pyramid.blv`. The keyed doors, chests and pools check the active character's items,
  or the cursor. The first character carries every key and scroll. The chapter selects that carrier for keyed
  checks, then moves each pool scroll to the cursor through the inventory screen. The cursor survives changes of
  active character caused by monster hits. A real five-minute wait wakes the party before the chapter saves.
- Switch event 29 is a mouse click, Space from in front of it finds nothing. It opens doors 37 and 38 over chest 44
  (keys 574, 537, bit 231). Flame Door event 31 takes 574. Chest 42 holds 573 and 538 (bit 229), the Water Temple door
  (event 11) takes 573. Chest 45 holds 576 and 539 (bit 232). Chest 43 takes 576 and holds 577 and 542 (bit 230).
  Bookshelves 26 and 27 give 540 (bit 234) and 541 (bit 233), each scroll comes in hand.
- Each code is spoken holding its scroll: pools 21 to 25 take `kcops`, `ulus`, `aruhu`, `yttocs` and `yoccm`, and
  clear bits 229, 232, 234, 233 and 230. The Well of VARN (event 1) takes `krik`, clears 231 and shows "The waters
  part.". The well is two pressure plates side by side, faces 226 and 3293, and
  `walkOntoMM6CampaignChainIndoorEventPlate` stops on either.
- Control Room Entry event 35, then chest 41 takes 577 and gives the Control Cube 456 (bits 42 and 195). Out through
  event 17. The Oracle's topic 76 takes the cube for award 34 and 500,000 experience each, topic 77 sets bits 169 and
  235 and moves Nicolai (NPC 13) from topic 25 to 26.

The guardians at switch 29, two Djinn and an Efreet, are not fought. The party works the switch with them next to it,
takes the chest and moves on, and the chapter's experience is exactly the Oracle's 2,000,000. Fighting isn't a way
past them for C1's party, whose weapons are at skill 1. Its hits on VARN's guardians land for 2 to 18 after the
physical resistance roll, and each character attacks about once every 180 recovery ticks. Their hits stop a route that
doesn't allow for them, in two ways seen in runs on the real C6 save:

- A hit leaves the character a short recovery, and a hit on the active character moves the active character to the
  next one. A check made right then reads the wrong backpack. In one run every keyed check passed up to pool 25, where
  a hit during the walk onto the plate left the pool silent. A player steps onto the plate again with the carrier
  selected, and so does the chapter.
- The Djinn's special attack, a 44% roll per hit at its level 44 saved against Endurance as
  [MM6 combat and monsters](mm6-combat-and-monsters.md) describes, put the first character to sleep within 30 frames
  of the switch in a run that stood there longer. A sleeping character can't be selected, so the Flame Door answered
  "The door is locked". The chapter leaves the switch as soon as the cover is open and the carrier isn't slept on the
  real C6 save. If a later change to the RNG stream lets the sleep land, C4's fixture, no damage inside the dungeon,
  also blocks special attacks on all three monster hit paths.

The guardians' actor indices differ between runs that reach the tomb by different routes, so C7 doesn't name them.

### C8 route

C8 passes on the real C7 save, run through C0 to C7 in fresh processes, with no fixture beyond C1's party strength. It
also takes the Control Center's blasters, which no earlier chapter took and the hive's reactor needs, as it takes no
physical damage.

- Starts on `outc2`. Down to the Oracle through the High Council (event 49), her screen still raised from C5, and
  through her way down to the Control Center (house 170, open since C7's Kreegan topic set bit 169).
- The terminal (event 61) teaches every character Blaster at 1 and sets bit 276. Storage containers 2 (event 31) and 1
  (event 30) hold two blasters and a blaster rifle, and one blaster. Back up through event 70 and out of the Oracle
  through event 50.
- A party that had been to the Control Center couldn't save. The PRKM and TIMR save sections refused `sci-fi.blv`, the
  one MM6 map with a hyphen. Fixed, with `MM6ControlCenter.SavesInTheControlCenter`.
- On `outd3`, Castle Ironfist's door (event 43) leads to the throne room, house 154. Nicolai (NPC 13), topic 26 The
  Third Eye: bit 96, his topic moves to 27 and the Oracle's second topic clears.
- The well by the castle (event 231) is a water face inside a rim. Space from beside the rim runs it, a mouse click
  needs the party within 200 units. With bit 96 it gives the Third Eye 446 and sets bits 305 and 196.
- Nicolai's topic 27 takes the Eye, gives the active character Tanir's Bell 461 and sets bit 197. The King's Library
  door (event 42) opens house 168, which with the bell carried plays `archie` once and becomes 553. Archibald (NPC 12),
  topic 30: the Ritual of the Void 544, bits 177 and 198 set, 197 and 235 cleared, 50,000 experience each, and he
  leaves, which empties the room to 554. The library door leads to 554 from then on.
- Items a script adds come in hand, and the chapter puts each into the first character's backpack.
- Reputation falls from 1600 to 672. The release's Subtract 1000 keeps only its low byte, 232, as MM6.exe does, and runs
  once for each character.
- Nicolai's circus quest (bits 90 and 95) is not on the way. His Third Eye topic sits in his second slot whatever his
  first holds.

C8 ends on `outd3` with the Ritual, the bell, three blasters, a blaster rifle and Blaster 1 on every character, the
state the hive's reactor and its exit obelisk need in C9. The blasters are in the first character's backpack, not
equipped.

With nine saves the chain's save helper scrolled the Save menu one slot short of the top and saved over
`save000.ec6`. It now clicks up until the new slot is selected, and checks that before it saves.

### C9 route

C9 passes on the real C8 save, with C1's party strength and no damage inside the hive, the C4 fixture. It ends the
chain with the game won and the party in New Sorpigal.

- Starts on `outd3`. The first character hands a blaster to each of the others through their portraits, each wears
  it from the backpack, and the first character wears the blaster rifle. Nobody wore anything before.
- `outa1` event 90 leads into `hive.blv`, unless quest bit 237 says the party already escaped.
- Chest 2 (event 42) holds the Hive Sanctum Key 570. The sanctum door (event 6, door 6) reads the active character's
  items, takes the key and opens, and says "The door is locked" otherwise.
- The Demon Queen (actor 1, monster 172) and the reactor (actor 0, monster 173) each have 1,300 hit points. Four
  blasters at Blaster 1 kill both. The queen sets bit 202. The reactor, with the Ritual carried, sets bit 180, summons
  16 hive guards and puts the party at the hive exit.
- The exit obelisk (event 60) needs bit 202. With the Ritual it sets bit 237, clears bit 198, takes the Ritual, gives
  award 36 "Destroyed the Hive and Saved Enroth" and opens the win screen. Without it the game is lost. The win screen
  writes `MM6_Win.Pcx`, the farewell box follows, and the party goes on at New Sorpigal's start.

Killing the queen sets no award and no fine, as in MM6.exe (`MM6MonsterFamilies.KillingFinesNobody`).

## GrayFace fix progress

On 2026-11-15 the owner decided MM6 fixes every bug the GrayFace MM6 Patch 2.5.7 fixes, GrayFace's way or a better
one. A fix that changes game logic sits behind a `gameplay.fix_*` flag that defaults on. Item numbers below are the
ones in [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md).

Landed:

| Items | How |
| --- | --- |
| C3, C5, C7, C17, C20, C21, C27, C28, C29, W3, W6, W11, W14, W16, W17, W24, W27 | Already right in code. Those without an MM6 test got one in `GameTests_MM6GrayFaceShared.cpp`. |
| C10, C13, C14 | `fix_condition_spells` for all eight condition cures, `fix_water_walk_mana_drain`, `fix_stronger_shorter_buff` |
| C2 | `fix_monster_paralyze`. Test `MM6MonsterSpells.ParalyzeHoldsOneCharacter`. |
| C9 | `fix_finger_death_bug`. Test `MM6LightDarkSpells.FingerOfDeath`. |
| C19 | `fix_starburst`, covered with the flag on and off by `MM6ElementalSpells.StarburstRangeLimit`. |
| W3, W21 | `fix_infinite_scrolls` for W3's scroll part and W21. W3's chest and attack parts were already right. Tests `MM6ItemUse.RecoveringCharacterCantReadScroll` and `CureWoundsScrollAsksForItsTarget`. |
| W20 | The shared `destroy_discharged_wands`, off by default, keeps an empty wand that breaks on the next attack. Test `MM6ItemUse.WandCastsItsSpellAndRunsDry`. |
| W10 | `fix_travel_spells`. Master Town Portal pauses, costs no turn when its screen is closed, autosaves only across maps and takes recovery after the autosave. Lloyd's Beacon autosaves before its charge. Tests `MM6TravelSpells.ClosingTheTownScreenCostsNoTurn` and `MasterAutosaveKeepsTheUnspentCast`. Enchant Item's item screen pauses through the shared `GetCastSpellInInventoryWindow`, with no flag. |
| C11 | Not applicable on the GOG executable, checked again 2026-11-26. The patch's doubled Master value goes through the Expert doubling, so Charm keeps MM6.exe's durations with no flag. |
| C6, C18 | `fix_recovery_enchant`, `fix_turn_based_turn_time` |
| C8 | `fix_weapon_skill_hirelings` for the Expert recovery cut. The attack, damage and armor points and the dropped Armsmaster route follow MM6.exe, no flag. |
| C26 | No flag. MM6.exe plays the mace swing for clubs, the port was wrong. |
| C22 | No flag. MM6.exe, which already carries Mok's patch, halves armor and shield recovery penalties at Expert and drops them at Master, as `skilldes.txt` says. The port used MM7's table. |
| W1, W7, W8, W9 | `fix_map_timers`, `fix_travel_autosave`, `fix_travel_speech_delay`, `fix_flying_border_offer` |
| W2 | `fix_inactive_party_events` |
| W4, W5, W18 | `fix_new_day_at_month_start`, `fix_sunrise_light`, `fix_buff_duration_text` |
| W19 | `fix_stats_screen_condition`. The display order was already GrayFace's through `alternative_condition_priorities`. |
| W22, W26 | `fix_wasted_black_potion`, `fix_shops_buying_blasters` |
| W15 | `fix_door_state_switch`. No shipped script uses door action 3, so it is unit tested only. |
| C12 | `fix_spells_cost` |
| C4 | `fix_bonus_damage_resistance` for the relics Hades, Ares and Artemis and the elemental weapon enchantments. Tests `MM6ArtifactEffects.RelicsAddElementalDamage` and `MM6WeaponEnchants.ElementalEnchantmentsAddDamage`. |
| C25 | `fix_item_generation` for the filtered kind rolls that shops and `GiveItem` kinds use, as the patch does. The any-item roll that chests and `GiveItem` kind 0 use is corrected unconditionally in `pickChestBaseItemId`, owner decision 2026-11-22, which the patch leaves alone. Unit test `MM6ChestGenerationGuard.BasePickerGivesEveryItemItsWeight`. |
| Data fixes | `fix_data_files`. Recognized script and text table corrections by file hash in `MM6DataFixes.cpp`, map fixes through owner-provided `*.games.lod` overlays with original map indices, W29 included. `MM6DataFixes.*`. |
| W28 | `fix_incapacitated_skill_identify` for the skill half, in the item info box. The paid shop half has no flag, MM6.exe already refused it. |
| W12 | `fix_unopened_chest_artifacts` for the respawn refund. Event opcode 69 `RefundChestArtifacts` runs without a flag, no shipped script uses it. |
| W13 | `fix_chest_overflow`. Reorder by value and compaction, only for a chest that overflows, and what still has no room on a second page. Beyond GrayFace, whose reopen step pages replace. |
| None | `fix_valeria_shield`. Beyond GrayFace, the patch misses it: Valeria halves arrows from the hand, where MM6.exe looked in the armor slot. |
| None | `fix_expert_blaster`. Beyond GrayFace, the patch misses it: Expert blaster adds its skill to attack twice, as `skilldes.txt` says, where MM6.exe added it once. |
| None | `fix_border_autosave`. Owner decision, GrayFace leaves it vanilla: the border autosave stands the party inside the edge it crossed. |
| None | `fix_knocked_out_border_offer`. Beyond GrayFace: a party in which nobody can act isn't offered the border trip. |

Open:

| Items | What is left |
| --- | --- |
| C24 | Doesn't reproduce. MM6.exe's own walking edge check, which we port, keeps chasing monsters on their ledges. Needs a vanilla case that falls. |

## Latest lane results

Round six, merged into `claude/mm6` through `76a10936c`. Each merge message records the checks its lane ran. None of
them ran the chain, and the combined gates follow on a frozen commit.

- **Blockers.** items-use `8c49703e9` closes B1, B2, B3 and B6: spellbooks, scrolls, wands and the Acolyte and Piper
  abilities follow MM6.exe, and a throw with a window open now exits instead of aborting. combat-channels `5db437287`
  closes B4, B5 and B7: weapon enchantments, bow slaying, the Force stun and the Paralyze and Toxic Cloud monster
  spells.
  events-saves `bcd337126` closes B8 and B9 and adds saving in turn-based mode and with an item in hand, the any-item
  roll correction and tests for every class promotion.
- **Spells.** spells-elemental `cd6e23901`, spells-spirit-body `39d9e659c`, the Light spells `0b0f9b54e` and
  `8566482ab`, Town Portal and the Gate Master `5308c3681`, Lloyd's Beacon `aee09ad8b` and the Dark spells `c5bec6aa7`
  admit every regular player spell. `b188eb762` releases the item target after Golden Touch consumes it.
- **Houses.** Codex's temple blessings `8112f57ae` grant MM6.exe's donation blessings and keep Guardian Angel in party
  slot 8. houses `94f98289d` restores resident weekday and news topics, refreshes street news on map load and reports
  an already-known guild skill.
- **Rules.** `252885fdd` integrates the monster AI hostility steps, water, spawner, melee, blaster, hireling,
  monster-cast, potion, timer, nested-question, well-RNG and inactive-event corrections. `eb03a82d5` fixes the rest
  screen crashes and throws a dropped item toward the mouse, as MM6.exe does.
- **Edges.** edges-final `34e464f58` lands a party on oute3's west edge line and offers the border trip, lets a monster
  fall off a retracting lava bridge in the Supreme Temple of Baa, drops the MM7 undead filter from the quick-cast pick,
  casts debug all-magic at Master and resets the selected spell between tests.
- **Media.** `622fcdaaa` integrates portraits, buff overlays, fog, torch light, spell trails and impacts, chest art,
  voice feedback, title music offset and pressed menu art. `bbcd6ef02` adds the inventory character-cycle policy.
  `715718978` adds well visibility, native credits with project attribution and MM6 monster popup offsets.
  save thumbnails `24413b494` shows a viewport thumbnail in the Save and Load menus.
- **Data corrections.** `f5282bd60` applies recognized script and text table corrections in memory and loads
  owner-provided map overlays with original map indices. Local archives stay unchanged.
- **Side quests.** side-quests `15e526724` covers the journal's side quests by town in `MM6SideQuests*`, and the Seer's
  pilgrimage and lost-item topics now follow MM6.exe, see [MM6 events](mm6-events.md).
- **Union.** `b8aae5acb` and `76a10936c` combine the verified MM6 core with current MM7 source, so both titles share
  one revision for the final gates.

Earlier integrated work:

- **Campaign.** chain-c9 `4fad41c2f`: the hive finale, so the chain runs from New Game to the win screen.
  nicolai-travel `dee2554d4`: global event 20 sends Nicolai off after a rest.
- **Items and chests.** chest-fixes `1e7bc29de`: chest gold piles pay out, right-click works on every chest page,
  Poison Resistance reads as Body. ground-items `f369d71e9` and loot-saves `7c8aebbea`: every placed and generated item
  keeps its native record, so a party carrying one can save. artifact-effects `2c12deef8`: the relics' hit effects
  (GrayFace C4), Conan's slaying, regeneration and drain, the spell boosts and `fix_valeria_shield`.
- **Combat and monsters.** skill-bonuses `47180a87c`: attack, damage and armor class from MM6.exe's skill bonus
  routine. monster-types `c12ddf380`: no MM7 peasant fines, MM6 reputation and family aggro, sea monsters stay in the
  water. expert-blaster `2906b8411`: `fix_expert_blaster`. encounter-spawner `f08fb034a`: MM6.exe's encounter ring
  and level odds.
- **Travel.** travel-recovery `9a4383b34`: a border trip clears recovery and daily casts. border-autosave `5a2064544`
  (docs), border-autosave-gap `d3a7e022c` (`fix_border_autosave`) and border-respawn `957917d84`
  (`fix_knocked_out_border_offer`). map-byte-overflow `2830126a2`: map variables saturate and wrap as MM6.exe does.
- **Houses, NPCs and sound.** greeting-speech `2c8d363ad`, voice-variants `63c50d4e4` (MM6.exe's speech and take
  tables), house-sounds `81420ea89`, resident-hiring `14deda02e`, jail `97b691e91`, shop-screen `12bf63835` (speech,
  hover quotes, the right-click info box and GrayFace W28's skill half).
- **Spells and UI.** spell-popup `e5d2d50f1`: MM6.exe's spellbook popup. spell-on-item `2601ffe1d` established the
  Enchant Item and Golden Touch target routing, both now implemented. gf-w19 `c18004694`: `fix_stats_screen_condition`.
- **Mods.** atlas-mods `0259f9beb`, fortunes-turn `bdf09ba82`, chest-reroll `ac5c51264`, mod-followups `6d60bd415`
  (Circus prize trades, artifacts released under All Artifacts) and `27019e9fa`, which folds chest reroll into
  Fortune's Turn with one Atlas choice.

## Owner playtest build

The installed MM6 helper is the Release arm64 build from `e824e1bae`, installed 2026-12-02 with the owned
dependencies. It includes the interaction repairs, remappable flight controls and optional Minotaur Cleric,
alongside the earlier campaign work. Its build record and compiled version name `ECv0.1.1-902-ge824e1bae`.
MM7 and MM8 retain their `b6c2c3044` helpers and build records. See [final installed candidate](#final-installed-candidate).
The earlier `6e779e1dd` installation's stale configure-time version label is historical.
The MM7 build is tracked on [MM7 status](mm7-status.md). The MM6 helper
reports `git describe` as its version, see [Releases](releases.md#packaging-follow-ups). The previous installed bundle
was deleted without a backup, profiles and saves were left in place.

The HUD's compact bottom-left grid shows skull/X for monster loot and chest/X for chests and other rewards.
The owner's saved preferences are preserved. Earlier C0 to C9 evidence with Fortune's Turn and All Artifacts
belongs to the historical installation records. This replacement receives interaction, equipment, unit, save and
shared-core checks.

The owner's 2026-11-23 session on the previous helper, `626f5f431`, crashed when a Cleric read the First Aid
spellbook. That crash is fixed in the installed build. See
[playthrough go/no-go](mm6-playthrough-go-no-go.md#b1-crash-report).

## Source

- [MM6Executable.h](../src/Engine/MM6/MM6Executable.h)
- [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h)
- [GameConfig.h](../src/Application/GameConfig.h), the `gameplay.fix_*` flags
- [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp), [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- [MM6CampaignChain.cpp](../test/Bin/GameTest/MM6CampaignChain.cpp),
  [GameTests_MM6CampaignChainC6.cpp](../test/Bin/GameTest/GameTests_MM6CampaignChainC6.cpp)
- [GameTests_MM6GrayFaceShared.cpp](../test/Bin/GameTest/GameTests_MM6GrayFaceShared.cpp),
  [GameTests_MM6Finale.cpp](../test/Bin/GameTest/GameTests_MM6Finale.cpp)
- [run_mm6_firstmap_gate.py](../tools/run_mm6_firstmap_gate.py), [run_mm6_map_sweep.py](../tools/run_mm6_map_sweep.py),
  [run_mm6_combat_sweep.py](../tools/run_mm6_combat_sweep.py), [run_mm7_campaign_chain.py](../tools/run_mm7_campaign_chain.py)

See also: [Playthrough go/no-go](mm6-playthrough-go-no-go.md), [Open questions](open-questions.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Releases](releases.md)
