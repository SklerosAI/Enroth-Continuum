# Docs log

Append-only record of dated milestones, one line each, newest last. Per-change detail lives in git history.

Format: `- YYYY-MM-DD: what landed.` See [SCHEMA.md](SCHEMA.md) for what earns a line.

- 2026-11-05: LLM wiki started from the CRC llm-wiki-memory-template. MM6 F2 research froze its structural findings
  on tables, spells, items, monsters, events, media and saves.
- 2026-11-05: MM6 F3 original-file identity guard and read-only preflight accepted.
- 2026-11-06: MM6 F4 runtime work began. Event variables, house service data, transport menus, chest generation and
  placement, raw inventories and the first-map save candidate landed behind headless tests.
- 2026-11-07: MM6 save versions v3 to v6 staged, with indoor and outdoor actor, decoration and sprite replay. MM7
  self-contained Mac source, private data path and system OpenGL cutover verified.
- 2026-11-09: MM6 first-map consolidation checkpoint. MM7 save and combat repair gate passed.
- 2026-11-10: MM7 Castle rebuild, raid and Xenofex routes, rolling playtest recording and scroll cancellation.
- 2026-11-11: MM7 working gate closed. First MM6 working fixes integrated, including party death and save anywhere.
  Atlas MM6 launch and party creation fixed.
- 2026-11-12: MM6 campaign chain chapters C2 to C6 verified. MM6 books, house and shop screens and missiles fixed.
- 2026-11-14: MM7 Dark campaign verified through C7 and its ending. Light C6 route verified.
- 2026-11-15: MM7 full gate and side-quest durability closed, all promotions covered, Dragon Cave combat crash fixed.
  GrayFace MM6 Patch 2.5.7 pinned and cross-referenced, owner decided MM6 fixes every GrayFace-listed bug.
- 2026-11-16: `ECv0.1.0` tagged. MM6 services, menus, hirelings, rest and time rules merged.
- 2026-11-18: MM6 lanes began merging into the `claude/mm6` integration branch. Fourteen lanes landed, including
  GrayFace fixes C6, C14, C18, C26, W1, W2, W7, W8, W9, W22, W26 and W28, rules read from `MM6.exe`, street NPC talk,
  shop menus, wall plates and offline fixtures.
- 2026-11-19: The LLM wiki, the project notes and the tracked agent coordination files consolidated into `docs/`.
  Per-lane handoff files retired.
- 2026-11-19: MM6 chain chapter C7 and GrayFace fixes C8, C12 and C25 merged into `claude/mm6`. C24 doesn't
  reproduce.
- 2026-11-20: MM6 chain C8, GrayFace C22, W12, W13 and W15, chest pages, the All Artifacts mod for MM6, artifact
  saves, MM6 loot and artifact bonuses merged into `claude/mm6`.
  Chest fixes reverted, patches kept.
- 2026-11-21: MM6 chain chapter C9 merged, so the chain runs from New Game to the win screen. Chest fixes re-merged,
  with ground items, greeting speech, border autosave and artifact effects.
- 2026-11-22, by Codex: merged chest reroll into Fortune's Turn for MM6, kept the chest button independent of the
  bottom-left HUD X, and retained independent All Artifacts selection. Passed 412 regular MM6 tests without skips,
  44 fresh-process gate children, 13 item/save-section units, all ten enabled-mod campaign chapters, six native-GL
  mod controls and a hidden native-GL capture. Launcher checks and changed C++ lint passed. Source merge: `27019e9fa`.
- 2026-11-22, by Codex: installed a verified Release arm64 Atlas with MM6 source `626f5f431` and MM7 source
  `014514250`. Both helpers use Apple system OpenGL and system-only dynamic libraries. MM6 PNG is static.
  Installed bytes matched staging, deep strict signatures passed, and the visible Atlas showed MM6 Fortune's Turn
  and All Artifacts enabled. Deleted the old installed app and superseded staged bundles without retaining a backup.
- 2026-11-22: Twenty-two MM6 lanes merged into `claude/mm6`, among them skill bonuses, monster families, the encounter
  spawner, the shop screen, resident hiring, jail, Fortune's Turn and chest reroll for MM6.
- 2026-11-23: First owner session on the installed `626f5f431` MM6 helper crashed reading a spellbook. The MM6 docs
  were checked against the code, and the [playthrough go/no-go](mm6-playthrough-go-no-go.md) page was added at NO-GO.
- 2026-11-23: MM7's full suite and both C0-C7 chains passed again on `codex/mm7`, which rates an MM7 playthrough GO.
- 2026-11-25: MM6 source integrates the B1 to B9 crash fixes, houses and rules corrections, Town Portal, all Light
  spells and media checkpoints. A single headless party learns all 99 spellbooks through item use. Combined gates,
  the remaining spell and media work and a new installed candidate remain pending.
- 2026-11-25: The three MM6 data-correction thrusts merge after the integrated suite passes. Recognized scripts and
  text tables are corrected in memory, and owner-provided map overlays preserve original indices. Local archives stay
  unchanged. The shared Golden Touch cleanup prevents later inventory clicks from remaining locked.
- 2026-11-25: Current MM7 audit, acceptance, Dragoon and source-owned build facts move into canonical docs. The
  138-reference installed assessment remains dated, and later source still requires its combined candidate gates.
- 2026-11-26: Current MM7 source and the verified MM6 core consolidate with canonical docs and native Atlas controls.
  Focused source gates pass, including both titles and the surviving Dragoon checks. The installed app and live saves
  remain unchanged while the remaining MM6 lanes and final common-binary gates continue.
- 2026-11-26: MM6 round six merged into `claude/mm6` through `76a10936c`. B1 to B9 closed with input tests, all 99
  player spells admitted, Town Portal, Lloyd's Beacon, save thumbnails, side quests, promotions, the west-edge landing
  and the lava bridges covered, and the MM6 core joined with current MM7 source. The playthrough stays NO-GO until the
  chain, the first-map gate and a new installed helper pass on one frozen commit.
- 2026-11-26: Consolidated `fe4cdeab7` passes the final source-owned Release MM7 default and enabled matrix, all 28
  save pairs and all three ending chains. The installed app and live saves stay unchanged. MM6 campaign validation
  and ordinary Mac acceptance remain separate.
- 2026-11-26: Common candidate `6e779e1dd` passes the fresh MM6 C0 to C9 chain. Its byte-identical runtime helpers
  retain the MM6 suite, first-map gate and MM7 default repeat at `8bf46bef1`. Earlier MM7 enabled and durability
  gates keep their recorded artifact identities. The signed Atlas candidate is staged. Installation, Atlas launch
  and ordinary visible acceptance remain deferred.
- 2026-11-26: Installed the verified common `6e779e1dd` Atlas through an atomic app exchange. Exact bundle identity,
  signatures, architecture, linkage, both build records, MM7 copied-save admissions and same-version helper
  snapshots pass. MM6 headless title/data startup passes. Original saves and settings remain unchanged, with a
  verified private safety copy. The superseded app and duplicate stage were removed. Ten hidden installed-HTML
  views pass with synthetic state and an inert bridge. Actual Atlas startup and ordinary Mac acceptance remain open.
- 2026-11-26: MM7 source `5f10b478b` adds a read-only Session mods panel to the pause menu. Six MM7 cases, one MM6
  isolation case, all 1,137 unit checks without skips, style and scoped clang-tidy 22 pass. An absent-entry negative
  control fails as expected, and four hidden frames are inspected whole. The installed `6e779e1dd` predates this panel.
- 2026-11-26: `8b860dc2a` adds seven compatible MM6 party buffs cast through the spellbook in one session. Continuous
  tapes check prior effects, exact mana, recovery and HUD draw calls. The original focused cases and all-99 book
  learning sweep remain. The omission negative fails as expected, focused MM6 and MM7 controls, style and scoped
  clang-tidy pass. The installed helpers' older configure-time version string is recorded separately from the
  verified candidate hashes and build records. The next common build will refresh that metadata.
- 2026-11-26: Merged Claude's tested small-gap and rescue-cell lanes with the verified MM7 panel, consolidated
  casting and save repair. The cell routes now walk through keyed doors. `ddba49b22` preserves v7 generated NPC
  and gameplay RNG owners, retains legacy v7 admission and adds ordinary in-flight projectile Save/Load coverage.
  Its 27 focused MM6 cases, six MM7 controls, all 1,140 units without skips, style and scoped clang-tidy pass.
  Independent replay omissions reproduce the intended NPC and RNG observations. Three hidden NPC references pass
  whole-frame inspection. They are reference views, not save-replay or owner-play evidence. Final common-artifact
  rebuild and full gates remain pending. The installed `6e779e1dd` and owner saves remain unchanged by source work.
- 2026-11-26: Final common `0c6f95bab` Release gates pass and the refreshed Atlas replaces the installed app.
  Both helper build records and compiled version labels identify the frozen runtime. The complete MM6 suite,
  first-map gate, MM7 default/enabled matrix and baseline fresh-process durability pass. MM6 fresh and resumed
  chains pass after a test-only C7 input correction. Old-v7 continuation remains accepted. Installed copied-save
  checks match staging, all protected originals remain unchanged and a fresh verified safety copy is retained.
  The superseded app and duplicate stage are removed. Ordinary Mac, audible, recording and long graphical
  acceptance remain owner-only. Later test/docs commits do not change or relabel the frozen production helpers.
- 2026-11-26: Removed both fully merged temporary MM6 worktrees and their refs through Git after the owner
  authorized an alternative to managed archival. Clean source and dependency checks precede removal, with a small
  public dependency-history bundle retained privately. One continuing checkout per title and the current chat's
  neutral checkout remain. Both titles' recorded pre-playtest gates pass. The installed app and saves are untouched.
- 2026-11-27: MM6 owner-repair source restores armor arms and class-relative creation colors, retains native records
  for mixed potions and adds two optional vanilla MM8 Minotaur appearances to the four-person party. Installation
  and broader acceptance remain pending. Vanilla MM8 is the first MM6/MM7 Minotaur class-mod baseline.
- 2026-11-27: Added the optional Minotaur Cleric class family to MM6 and MM7 with native Cleric promotion quests,
  Cleric spell points and shared equipment restrictions. Both borrowed appearances and MM7 equipment renders pass
  focused checks. MM8 Light or Dark character creation remains planned. Installation remains pending.
- 2026-11-27: Added the MM8 wiki section and verified the owned installer against the existing extracted installation.
  Local assets are ready for discovery. The temporary comparison extraction is removed, and the MM8 runtime remains gated.
- 2026-11-27: Codex and Claude cross-review a unified full-MM8 implementation plan, architecture and data/rules research.
  Local inspection establishes language archive layouts, candidate map/table/event adaptations and GOG rule-table locations.
  The plan favors shared mechanisms, translated IDs, a roster view and native-first saves. No runtime code changes.
- 2026-11-27: The owner authorizes MM8 implementation with custom Inn recruit connections, Dragoon, Minotaur
  Self/Light progression to GM at Lord, Fortune's Turn and the other existing mod ports. The roadmap adds P9 and
  a dedicated mod specification. Runtime acceptance remains open.
- 2026-11-27: MM8 foundation adds explicit startup identity, data/profile/config dispatch and isolated CLI/test
  selection. Startup refuses the unavailable runtime before touching profiles or data. The roadmap defers an Atlas
  MM6-to-MM7-to-MM8 party interpreter with case-by-case and procedural conversion policies.
- 2026-11-27: Integrated Claude's MM8 language archive foundation, preserving full names and converting wide payload
  headers in library/tool consumers. Runtime archive-role and audio integration remain open.
- 2026-11-27: Integrated MM8 executable rules and map/binary-record readers. Runtime resource providers now select
  MM8 language archives and resolve sound-table names to WAV entries, with older-title routing preserved. C4 event
  and C5 text-table foundation milestones remain active, with incomplete gameplay still refused at startup.
- 2026-11-27: Integrated C4 MM8 event-dialect parsing, including variable/selector translation, changed instruction
  widths and malformed-input refusals. Unported execution stays explicit and gated. C5 text-table work continues.
- 2026-11-27: The owner selects Dragoon and Minotaur as the first Atlas transfer cohort and plans both families for
  MM6/MM7/MM8. Minotaur gets full Self/Light, with Dark on MM7's evil route. This addition is planning only.
- 2026-11-27: Integrated the first C5 map, transition and autonote text readers, with bounded map indexes and native
  base-map coverage checks. The owner sets the input-driven headless MM8 first-map and house session as the active
  boot goal. Remaining tables, roster/creation/runtime bindings and higher-note persistence stay open.
- 2026-11-27: Added the owner's standalone Atlas Arcomage goal after MM8 delivery, independent of MM7/MM8 campaign
  sessions and state. This is deferred planning and does not change the active MM8 boot goal.
- 2026-11-27: Added the deferred MM6 Arcomage quest goal: win at every inn to unlock a New Sorpigal chest with a
  custom artifact. Implementation and artifact design remain deferred.
- 2026-11-27: Specified The Three Rings of Arcomage as a planned trilogy collection in docs and Atlas, associated
  with future MM6 Arcomage. Ring effects, mastery limits, art, portability and uniqueness remain future implementation.
- 2026-11-27: The owner selects inherited OpenEnroth Arcomage as the shared foundation for planned MM6, MM8 and
  standalone Atlas versions, preserving MM7 and separating campaign adapters from common rules, cards and AI.
- 2026-11-27: Added the planned ArcoMage HD AI adaptation to docs and Atlas, with pinned decision-code and license
  references. OpenEnroth remains the shared Arcomage implementation. No AI code is imported.
- 2026-11-27: Added the planned per-title character-creation bonus-point mod to docs and Atlas, supporting higher or
  lower native budgets for new games while preserving native stat rules and existing saves. No override is active.
- 2026-11-27: Added occupied-member roster ownership, MM8 native terrain-bank projection, creation-rule helpers and
  explicit localized-image loading. Native creation, roster gameplay and headless runtime admission remain gated.
- 2026-11-27: MM8 native monster, hostility, house and spell catalog readers integrated; main-menu art and calendar epoch select MM8 explicitly. Runtime admission remains closed.
- 2026-11-27: Planned machine-readable gameplay interfaces and explicit endings across MM6/MM7/MM8 for eventual agent play, with a read-only Atlas roadmap entry after MM8.
- 2026-11-27: Added an isolated MM8 headless creation, first-map movement and house entry/exit path using native
  creation, portrait, starter-item, chest and house metadata. General MM8 launch and native saves remain closed.
- 2026-11-27: The isolated MM8 creation, walking and house gate passes with unchanged MM6/MM7 suite, save and
  campaign controls. General MM8 launch and native saves remain closed.
- 2026-11-27: Recorded trilogy Minotaur Cleric SP and equipment parity, MM7 priority, and planned MM8 Light/Dark creation choice.
- 2026-11-27: Installed the verified common `8803edfa2` Release with MM6 owner repairs and optional MM6/MM7 Minotaur
  Cleric. Unit, MM7 default/enabled controls, MM6 native/class controls and fresh C0–C9 pass. Copied MM7 loads match
  staging, all protected originals remain unchanged, and a verified external safety snapshot is retained. The
  superseded installed app and duplicate stages are removed. Ordinary installed-game acceptance remains open.
- 2026-11-27: Recorded planned MM7 Minotaur weapon and broken dual-wield presentation repairs, gameplay-portrait
  review, possible body scaling with no percentage chosen, and +2 starting Endurance for MM7 only. Armor appearance
  is accepted. No gameplay, asset or installed-app changes.
- 2026-11-27: Extended the planned Minotaur +2 starting Endurance bonus to MM6 and MM7, and added planned Master
  Merchant access in both games with ordinary training requirements. Owner feedback favors the MM6 presentation.
  No gameplay, asset or installed-app changes.
- 2026-11-28: Added the MM7 Minotaur race alongside the separate Minotaur-Cleric class, the owner's revised racial
  creation profile, Master Merchant access and native off-hand rotation with matching equipment click targets.
  Body and armor scale are retained. Gameplay portrait and weapon visual acceptance remain open.
- 2026-11-28: Minotaur race qualifies for Dwarf- and Goblin-restricted gear while retaining learned-skill, alignment
  and prohibited-slot checks. Hybrid weapon/body-armor skills cover Cleric access, with equipment-control regressions.
- 2026-11-28: Minotaur-Cleric can train Repair and Merchant through Master across its MM7 promotion family.
  Ordinary skill investment, lesson costs and teacher prerequisites remain, with Grandmaster Repair refused.
- 2026-11-28: Installed the verified `c17764f79` common Release with MM7 Minotaur race/class, racial profile, Master
  Merchant/Repair, cultural gear access and off-hand rotation. Unit, MM7 default/enabled and MM6 controls pass.
  Copied-save installed loads match staging, all protected originals remain unchanged and the superseded app and
  duplicate stage are removed. Gameplay portrait and general weapon visual acceptance remain open.
- 2026-11-28: MM7 custom-party audit adds Dragoon creation Plate and Grandmaster Water, plus final Minotaur-Cleric
  Grandmaster Armsmaster and Master Learning. Exact-party, vendor, spellbook and ordinary-teacher regressions added.
- 2026-11-28: Added the native MM7 Architect's Ring to Gina Barnes's existing championship chest, with learned-only
  utility bonuses, equipped Alchemy training permissions, persistent earned training and a separate unique-claim ledger.
- 2026-11-28: MM6 adds an inherited Arcomage championship, a locked New Sorpigal native reward chest and the optional v7 championship save owner.
- 2026-11-28: Revised the trilogy rings to temporary minimum skill/mastery grants and a distinct three-ring set
  granting Grandmaster Meditation, Alchemy and Armsmaster plus +5 once to learned native skills; MM6 retains Master.
  Added native MM8 championship/reward hooks, shared matching art, MM6 mastery UI fixes and new-Minotaur Endurance.
- 2026-11-28: Installed common Release `8301cfe93` with the trilogy rings and MM6 follow-up after 1,280 unit checks,
  full MM7 controls and title-specific restart gates. Copied-save installed loads match staging, all 122 protected
  files are unchanged, and superseded app/stage bundles are removed. MM8 saving and public admission remain closed.
- 2026-11-28: MM6 and MM7 Minotaur equipment gains compatible native MM8 models, distinct artifact skins and a
  fixed body/equipment fit. Native MM6 creation, class skills, trainers and developed-play audits accompany
  complete equipment catalogues and isolated hidden-render capture tests for both titles.
- 2026-11-28: MM6 Minotaur-Clerics gain learnable Sword and Dagger through Master, preserving native trainer
  requirements, starting skills and the nine creation choices; skill and dual-wield regressions cover the addition.
- 2026-11-28: Installed common Release `37fad26b5` after the full MM6 native/mod matrix, unit/MM7 controls,
  first-map and fresh/resumed save gates, and reviewed hidden Minotaur equipment catalogues. Copied-save loads
  match staging; all 122 protected files are unchanged, and superseded app/stage bundles are removed.
- 2026-11-28: Installed common Release `8873fa3cb` with MM6 chest collection, save-preview, native loading,
  dragon-icon and turn-based goblin-morale repairs after focused, unit/MM7, first-map and fresh/resumed campaign
  checks. Hidden menus/loading frames are reviewed. All 123 protected files remain unchanged, and old app/stage
  bundles are removed.
- 2026-11-29: Installed common Release `f0349739d` after the native MM6 enemy-AI audit across 173 variants,
  full MM6 and MM7 controls, first-map and fresh/resumed campaign checks. All 123 protected files remain unchanged,
  and superseded app/stage bundles are removed. Existing turn-based Fear is retained pending owner preference.
- 2026-11-30: Verified the MM7 native enemy-AI source audit across 264 variants, with six corrections, strict
  refreshed combat traces and full headless MM7, unit and MM6 isolation gates. MM6's approved turn-based Fear
  remains intact. The source audit does not replace the installed app.
- 2026-11-30: MM8 work pauses with every lane consolidated on `claude/mm8`: all MM8 spells, the spellbook, MM8 event
  meanings, house services, roster records, MM8's game screen and native map deltas run under MM8 rules. Saves,
  dialogue recruiting and the remaining screens stay open.
- 2026-11-30: Added a title-locked MM8 session-preview helper and Atlas launch action, with RAM-only user data
  and explicit save/load refusal. Headless tests cover preview admission and preservation of the live map session
  after refused persistence actions. Durable MM8 campaigns and ordinary Mac acceptance remain open.
- 2026-11-30: Installed common Release `3cf2dd2b4` with MM7 native AI fixes and the MM8 unsaved session preview,
  including native multi-audio movie playback. Full headless title matrices, campaign restart chains, copied-save
  loads and installed startup checks pass. All 123 protected files remain unchanged; superseded app bundles and
  duplicate stages are removed. MM8 saving, dialogue recruitment and ordinary Mac acceptance remain open.
- 2026-11-30: Prioritized a planned MM6 Fortune's Turn split into independent live checkboxes for monster loot
  and chests/garbage/other non-monster rewards, with separate persisted states. No runtime change is implemented.
- 2026-11-30: Added independent live Fortune's Turn controls to MM6 and MM7, with visible labels, On/Off text,
  tooltips and separate persisted preferences for monster loot and chests/other rewards.
- 2026-11-30: Installed Release `245088ff9` with the independent labelled MM6/MM7 Fortune controls after 35 focused
  headless checks and save-copy/startup verification. All 124 protected files remain unchanged. The old app and
  duplicate stage are removed, with a verified save/settings safety snapshot retained.
- 2026-11-30: Installed approved compact skull/chest Fortune controls in Release `b6c2c3044` after five focused
  headless cases and copied-save/startup verification. All 125 protected files remain unchanged. Superseded app
  and stage bundles are removed; a verified save/settings safety snapshot remains outside Git.
- 2026-11-30: Resumed MM8 source implementation with authored dialogue recruitment, occupied-member turn combat,
  title-owned autonotes, detached save-codec groundwork and stable custom recruit identity metadata. Unit and
  regular title suites, enabled mod controls and an MM7 fresh-process save pair pass. MM8 disk saves remain closed.
- 2026-11-30: Added basic native MM8 Inn hire/dismiss/rehire, retained world-source ownership, occupied portrait
  controls and lossless native character/party backing. Periodic full suites and final focused checks pass; the hidden
  Inn frame and an MM7 fresh-process save pair are verified. Native MM8 whole-session saves remain closed.
- 2026-11-30: Added detached native MM8 character/party field projection across all 50 records, the fifth character
  key and native five-column quick reference. Unit/MM8 suites, focused legacy controls, an MM7 fresh-process save
  pair and the hidden quick-reference frame pass. Whole-session saves and extended custom roster storage remain open.
- 2026-11-30: Preserved raw MM8 physical inventory backing and added explicit nonempty item scalar projection.
  Owner-local app packaging now uses the original executable's dragon icon. Unit/MM8 suites, focused legacy
  controls, fresh-process save checks and signed-helper icon verification pass. Inventory graphs and session saves
  remain open.
- 2026-11-30: Added detached ordinary MM8 inventory reconstruction and capture across all 50 roster records,
  preserving physical indexes, transfers and current vacated metadata. Actual input transfer/Inn retention, unit/MM8
  suites, periodic legacy suites, enabled reference gates and a fresh-process MM7 save pair pass. New-item factories,
  whole-session saves and extended custom roster storage remain open.
- 2026-11-30: Added explicit native MM8 item-owner codecs for actors, sprites, all 140 chest records and both map
  delta formats, plus pure generated-item creation/rebind helpers and numeric character award/event flags.
  Unit/MM8 suites, the owned-map chest sweep, focused legacy controls and a fresh-process MM7 save pair pass.
  Live producer activation, whole-session saves and extended custom roster storage remain open.
- 2026-11-30: Added detached native MM8 resistance, personal-buff and potion/daily-use field groups across all 50
  records. Raw bits remain lossless and unsupported runtime representations refuse before publication. Focused
  field controls, unit/MM8 suites and a fresh-process MM7 save pair pass. Complete character/session ownership,
  native lifecycle conversion and extended custom character persistence remain open.
- 2026-12-01: Activated native MM8 item producers and lossless live item owners through both RAM map parking
  routes. Inventory, paperdoll, chest, actor and sprite controls, full unit/MM8/MM7/MM6 suites, lint and a fresh-process
  MM7 save pair pass. The built helper retains the original MM8 icon. Native session saves, complete guild stock
  storage/restocking and extended custom character persistence remain open.
- 2026-12-01: Added complete native MM8 guild physical stock and 144-draw restocking, plus detached cursor,
  shop/guild item stores and checked refresh deadlines in the native party projection. Unit/MM8 suites, focused
  legacy controls and an MM7 fresh-process save pair pass. Native session saves and custom instance persistence
  remain open.
- 2026-12-01: Matched native MM8 Fly/Dragon Flight drain and travel-buff flag retention, composed audited party
  continuation fields and added native 551-row NPC ownership with canonical names and daily counters. Unit/MM8/MM7
  suites, focused MM6 controls and an MM7 fresh-process save pair pass. Native session save admission and custom
  instance persistence remain open.
- 2026-12-01: Added retained MM8 party-buff sources, detached native party buffs and overlay ownership, ordinary
  cast metadata and bounded overlay lifecycle/travel controls. Unit/MM8 suites, periodic MM7/MM6 suites, focused
  legacy controls and an MM7 fresh-process save pair pass. Native session saves, personal-buff lifecycle projection
  and custom character persistence remain open.
- 2026-12-01: Added MM8 personal-buff Set metadata for shared spells, racial abilities and twenty potions, exact
  cleared reset/expiry capture and lossless Hammerhands metadata across all fifty records. Invalid potion
  consumption refuses before effect/recovery publication. Unit/MM8/MM7 suites, focused MM6 controls and an MM7
  fresh-process save pair pass. Native session save admission and custom character persistence remain open.
- 2026-12-01: Added source-bound MM8 presentation/talk state, native beacon backing/lifecycle and explicit preview
  policy across all fifty records, copied coordinate preparation, independent party dimensions and native hazard
  timing. Unit/MM8/MM7 controls pass. Complete session assembly, fresh backing and custom persistence remain open.
- 2026-12-01: Added variable native MM8 save-envelope rewriting and complete-container construction with opaque
  preservation and native entry limits. Focused envelope, unit/MM8, periodic MM7/MM6 and fresh-process MM7 controls
  pass. Complete session assembly, durable MM8 save/load and extended custom persistence remain open.
- 2026-12-01: Added provenance-backed MM8 new-game capture and a complete detached native session packet with
  all-map structural inspection, current beacon PCXs, authored NPC resources and versioned gameplay RNG. Focused
  unit and input controls pass. Durable live continuation, native compatibility and custom persistence remain open.
- 2026-12-01: Added detached MM8 map item/door preflight, excluded MM8 from colliding legacy map-number corrections
  and extracted shared atomic save mechanics with MM7 policy preserved. Durable MM8 admission remains closed.
- 2026-12-01: Added bounded MM8 map decoding, copied entity-reference validation, detached session ownership and
  complete-packet retained recapture. Native actor/projectile spell IDs and Arcomage totals now have explicit owners.
  Unit/MM8 controls pass. Live publication, fresh-process MM8 continuation and custom persistence remain open.
- 2026-12-01: Added internal direct MM8 saved-world publication and full-session atomic file storage. Separate-process
  indoor/outdoor save/reload, read-only backup, RNG ordering and publication failure controls pass. Ordinary preview
  save/load admission, native import continuation and custom persistence remain open.
- 2026-12-01: Added native MM8 bounty/arena/Armageddon ownership, full unsigned16 resistance storage and ID-keyed
  fork claims/traits with paired producer-schema validation. Unit/MM8/MM7, focused MM6 and separate-process MM8
  continuation/failure controls pass. Ordinary profile admission, native imports, full custom persistence and campaign
  acceptance remain open.
- 2026-12-01: Added MM7/MM8 native Arcomage remaining-inn lists to the barkeep and paginated quest book, with
  title-specific ledgers, native hand-in cleanup and MM8's native parchment controls. Focused headless and hidden
  capture checks pass. Source only, installed apps unchanged.
- 2026-12-01: Added explicit isolated MM8 source-helper profiles, native save/load menus, frozen session resources
  and preallocated provenance commits without fresh-save fallback. Three separate-process GUI save/load, travel,
  retained-resave and read-only backup controls pass. Earlier unit/title and internal fresh-process checkpoints pass,
  with final committed-source regression verification pending. Installed previews, native imports, full custom-character
  persistence and campaign acceptance remain unchanged.
- 2026-12-01: Integrated the explicit MM8 native-profile save/load bridge and exhaustive implementation checklist.
  Fresh profile processes cover manual, quick, auto, backup and retained-entry paths. Current unit/MM8 baseline and
  manual-routing negative controls pass. Final revision, full campaign and installed acceptance remain open.
- 2026-12-01: Connected the MM8 date-bank source owner to events and session persistence, with synthetic fixtures
  for source ordering and full-bank continuation. Added shared look/flight key-binding controls, including MM6's
  missing entry point. Combined runtime verification remains pending.
- 2026-12-01: The date and controls source checkpoint passes regular MM8, MM7 and MM6 suites and all unit cases
  across default and enabled reference runs. Native MM8 controls art and all-title look/flight remapping are verified
  headlessly. Recorded external-data feasibility without relocating installed files.
- 2026-12-01: Native-compatible additional characters pass focused roster/session/Inn controls and separate-process
  external-manifest continuation, including reordered definitions and custom-only parties. Added the illustrated
  Dragoon/artwork guide. New classes, model registration and admission of new definitions into existing sessions remain open.
- 2026-12-01: Development builds, auxiliary MM8 checkouts, private evidence and captures moved to external APFS storage;
  progress captures now use a rolling 250-image pool with a frame after each development update.
- 2026-12-01: Native MM8 character presentation and SpecialJump continuation pass focused title controls and
  fresh-profile save/load/resave, including occupied-member falling reactions and frozen authored NPC residence
  bindings.
- 2026-12-01: Added MM8-specific Arena routing, resource-checked atomic fight generation, native per-visit rewards
  and occupied-character awards, with focused native-route, combat, refusal and retained-identity controls.
- 2026-12-01: Added MM8 full-word carried/bank currency through native operations, bank input, services, loot,
  UI and session owners, with separate signed EVT comparisons and checked RandomGold edge handling.
- 2026-12-01: MM8 trainer, Arena, unsigned-currency and existing-campaign recruit admission integrate with passing
  regular MM8, periodic unit/MM7, focused MM6 and fresh-profile continuation controls.
- 2026-12-01: Detached MM8 class-form rules and complete retained class bindings integrate with native parity,
  bounded ownership and promotion-graph controls. Live class registration remains open.
- 2026-12-01: Owner sets a 124 GB total SSD development budget and 3–4 implementation steps before routine test
  rounds. Full suites remain periodic integration checks.
- 2026-12-01: Compiler caches consolidate on the SSD with a 40 GiB allowance inside the 124 GB total budget.
  Build-version definitions now affect only Engine.cpp, and standalone object compilation uses the shared cache.
- 2026-12-01: SSD development adopts a six-worktree/agent/build ceiling and provisionally expands to 256 GB total
  with an 80 GiB compiler cache, pending clarification of the owner's 256 TB request.
- 2026-12-01: MM8 copied class factories and live calculation, equipment, attack, UI and trainer consumers integrate
  with focused native/custom counterexamples and shared-title controls. Production class admission remains closed.
- 2026-12-01: Complete MM8 class ownership and identity-only promotions pass separate-process save continuation and
  incompatible-provider refusal. Native text-tail ownership, staged creation reset and atomic EVT class instructions
  pass focused controls. Ordinary class-file and scoped quest admission remain open.
- 2026-12-01: Native MM8 Knight promotion input with 1–5 members, corrected/native empty fixed targets and copied NPC
  topic provenance with owned PressAnyKey and entry/exit continuations pass combined MM8/MM7/MM6 controls. Native
  InputString questions and scoped custom quest admission remain separate work.
- 2026-12-01: Added MM6/MM7 Fortune's Turn bookshelf book rewards with native weighted choices, separate
  exhaustion/use limits, inactive-event recipient retention and real mouse-face capture. Focused input, save/reload,
  disabled-mode and loot/shared-core controls pass. Source only, installed apps unchanged.
- 2026-12-01: Extended MM6 Fortune's Turn to the native mixed-item developer-area Shelves after an online/native
  loot-source audit exposed their distinct pool. Recorded remaining prop, mining, resource and paid-prize adapter gaps.
- 2026-12-01: Added MM7/MM8 native Arcomage remaining-inn lists to the barkeep and paginated quest book, with
  title-specific ledgers, native hand-in cleanup and MM8's native parchment controls. Focused headless and hidden
  capture checks pass. Source only, installed apps unchanged.
- 2026-12-01: Development builds, auxiliary MM8 checkouts, private evidence and captures moved to external APFS storage;
  progress captures now use a rolling 250-image pool with a frame after each development update.
- 2026-12-01: Shared wiki records the owner’s 3–4-step test cadence and six-checkout SSD ceiling. Local caches use
  an 80 GiB allowance within a provisional 256 GB total, pending the storage-capacity clarification.
- 2026-12-02: Native MM8 questions, owned answer continuations and actual NPC reply/menu return pass original-input
  and hidden-movie capture controls. Selected authored NPC definitions enable three-process riddle save continuation.
  Unit/MM8 suites and shared-title controls pass. Custom quest admission and native event cannonballs remain open.
- 2026-12-02: SSD development budget honors the owner's nominal 256 TB cap with physical image/backing-drive
  free-space checks; six-worktree, agent and build ceilings remain subject to RAM and disk floors.
- 2026-12-02: Native MM8 cannon input, ballistic/area damage, selected sprite rendering and three-process
  in-flight saves pass the periodic unit/MM8 checkpoint. Two expanded opt-in MM6 health-tape controls remain unresolved.
- 2026-12-02: Copied MM8 scoped promotion bindings, ordered detached quest staging and explicit resource
  ownership pass focused checks. Expanded MM6 event controls pass after isolating unrelated native actor attacks.
- 2026-12-02: Actual MM8 scoped promotion input publishes complete native/custom quest results before feedback.
  Native reward audio, bounded reply wrapping and safe modal ownership pass input/capture controls and the periodic
  unit/MM8 suites with shared-title controls. Authored quest save continuation and ordinary class-pack startup remain open.
- 2026-12-02: The audited MM8 custom promotion quest passes initial-save, fresh follow-up and retained-reload
  processes across all native/additional identities. Required-class refusals preserve the usable older backup and
  newer save. Ordinary class/quest-pack startup and other promotion families remain open.
- 2026-12-02: Ordinary MM8 class/recruit/promotion files pass complete preflight, real Inn/service/promotion input
  and fresh-process continuation with required-provider refusal. Configured previews fit the native panel/HUD.
  Periodic unit/MM8 suites and shared controls pass; other promotion families, custom protagonists and arbitrary models remain open.
- 2026-12-02: The MM8 class pack guide publishes complete independently authored class/recruit/promotion examples
  matching the accepted ordinary-file fixture, with profile installation, stable identity and compatibility rules.
- 2026-12-02: Native MM8 Set-to-Lich transformation, callback/continuation ownership and original promotion input
  verified with exact stored-field fresh-process reload and an unchanged pre-transformation backup.
- 2026-12-02: Sealed Cleric class-pack promotion, native held/active/grid item priority and bounded custom stats
  headers verified through actual input, full unit/MM8 checks and ordinary-file fresh-process continuation.
- 2026-12-02: Sealed Troll class-pack promotion with independent resident/topic ownership verified through actual
  input, ordinary-file fresh-process continuation and a hidden recruit offer. Single-frame room playback is repaired.
- 2026-12-02: Sealed Minotaur class-pack promotion with ordered dual-item cleanup and atomic completion verified
  through actual input, periodic unit/MM8 checks, a hidden sheet and ordinary-file fresh-process continuation.
- 2026-12-02: Sealed Vampire class-pack promotion with four item-presence replies and shared quest-bit ownership
  verified through actual input, complete feedback, a hidden sheet and ordinary-file fresh-process continuation.
- 2026-12-02: Sealed all six Dragon promotion sites, native certificate/story continuation and future NPC-news
  definitions; actual input, hidden renders, shared-title controls and ordinary-file fresh-process continuation pass.
- 2026-12-02: MM8 Dark Elf promotion packs preserve the actual street rescue/reward, dual completion flags and distinct house follow-up,
  with hidden captures and ordinary-file fresh-process continuation.
- 2026-12-02: MM8 Lich promotion packs preserve original jar branches, native transformations and registered appearance, with full-room captures and ordinary-file fresh-process continuation.
- 2026-12-02: MM8 Knight relocation and substitute follow-up pass ordinary-file continuation, closing checked promotion
  bindings across eight families and 25 explicit sites while preserving original-pair pack authority.
- 2026-12-02: MM8 registered starting forms pass actual creation, first-map grants and separate-process save/promotion
  continuation, closing CUSTOM-42 with native appearances and preserving native creation controls.
- 2026-12-02: MM8 detached appearance/model providers gain copied decoded-asset ownership and exact pose/equipment
  validation, with required-content refusal and explicit image fallbacks. A fresh displayed capture also verifies
  the creation panel color key and full-frame repaint. Live and durable custom appearance admission remain open.
- 2026-12-02: MM8 native model contracts derive from selected item/body rules and shared live layer roles. Creation
  restores both arm pieces, with displayed human, Minotaur and Troll captures and a full unit/MM8 checkpoint.
- 2026-12-02: Full MM8 body/arm review covers 240 native inventory scenes and all 24 creation previews. Whole-model
  preview fitting and cursor transparency are corrected, with the two empty native face-table slots distinguished from supplied appearances.
- 2026-12-02: Detached MM8 appearance files materialize copied PNG catalogs against selected renderer contracts,
  with strict JSON, bounded streaming and explicit fallback/refusal. Live and saved provider activation remain open.
- 2026-12-02: MM8 current/previous appearance and model versions gain complete required session ownership, with
  inactive/class coexistence, ordinary-file resave and missing-provider refusal before native-backup substitution.
- 2026-12-02: MM8's main inventory frame adopts native grid and figure bounds, aligns item input, and hides
  exploration controls over the character record, with a displayed capture and focused cross-title controls.
- 2026-12-02: Installed the MM6 interaction repairs and remappable scroll-flight controls, preserving protected saves and the MM7/MM8 helpers.
- 2026-12-02: MM8 character tabs align with the native frame, with inspected hidden captures and passing input and shared-title controls. Source only, installed apps unchanged.
- 2026-12-02: Detached MM8 registered-model scenes share native equipment roles and preserve physical item picking, with
  all native template contracts covered. Live custom-art integration remains open.
- 2026-12-02: MM8 registered paperdolls and HUD portraits gain projected rendering and owned pixel picking. Source checks pass, with profile activation and full registered-art acceptance open.
- 2026-12-02: MM8 registered equipment input validates copied body/detail fits before item movement, preserves class artifact rules and uses projected ring targets. Source checks and captures pass.
- 2026-12-02: MM8 packs load registered art. Creation stages independent class/model choices and preserves native voices. Inn artwork resolves registered busts and corrects native face indexing.
- 2026-12-02: MM8 saved-model fit admission and fresh-process appearance-file continuation pass, with atomic refusals and a hidden loaded-inventory capture. No app replacement.
- 2026-12-02: MM8 creation uses native portrait, font, skill/stat controls and bottom buttons. Independent voice input and inspected hidden captures pass. Installed app unchanged.
- 2026-12-02: MM8 registered creation preserves face-derived sex and independent voices through save/load. Female-human and Minotaur file gates and the loaded-inventory capture pass.
- 2026-12-02: MM8 creation help resolves the selected stats, class and skill page. Hidden captures and uncovered-text pixel checks pass. Installed apps unchanged.
- 2026-12-02: MM8 retained Inn recruits gain read-only character, biography and spellbook inspection. Input checks and hidden captures pass. Installed apps unchanged.
- 2026-12-02: MM8 bounty dialogue gains native board, progress and reward ownership. Focused transactions and hidden offer/reward captures pass. Combat and fresh-process bounty acceptance remain open.
- 2026-12-02: MM8 bounty attack input and four-process travel-autosave/manual continuation pass with explicit combat and board fixtures. Native town-hall and full campaign acceptance remain open.
- 2026-12-03: MM8 bounty dialogue passes deadline, missed-receipt and monthly-renewal checks. Original town-hall commands have no direct base-map bindings. Unmodified hunting remains open.
- 2026-12-03: MM8 bounty input completes native quest recruitment, granted equipment, normal-stat combat and a one-time reward. All 447 regular MM8 checks and three hidden captures pass; source only.
- 2026-12-03: MM8 temples select their native healing cue and refuse stale healthy-member actions without blanking the
  menu. Cure/revival, payment and tavern-aged controls, three hidden frames and shared-title checks pass; source only.
- 2026-12-03: MM8 inns use their original room clock and native rest screen. Eleven authored doors, quoted charges,
  restoration, native hit regions, three hidden frames and shared-title controls pass; source only.
- 2026-12-03: MM8 healing rest clears every occupied personal buff, including terminal members, and dawn waiting uses
  the native minute clock. Food/refusal/wait input, three hidden frames and shared-title controls pass with declared
  fixtures; source only.
- 2026-12-03: MM8 rest encounters require eligible map actors, avoid water/model bounds and select their native warning
  cue. Interrupted/blocked rest input, a hidden frame and shared-title controls pass with declared fixtures. Exact
  placement/RNG parity and campaign encounter rates remain open.
- 2026-12-03: MM8 rest food preserves native terrain prices, ignores MM7 follower/castle modifiers and displays zero
  food for paid rooms. Terrain input, three native tile providers, eleven inns, four hidden frames and shared-title
  controls pass with declared fixtures. Installed apps remain unchanged.
- 2026-12-03: MM8 Merchant pricing adds Glamour once and retains registered rank caps. All eleven inn food
  transactions, refusal/retry controls, three hidden frames and shared-title checks pass with declared fixtures.
  Installed apps and live profiles remain unchanged.
- 2026-12-03: MM8 paid-departure autosaves and scheduled transport route input pass native ordering, fresh-process save/load and shared-title controls.
- 2026-12-03: MM8 creation passes final-backbuffer scaling and window-coordinate input in five hidden window modes, with the installed helper unchanged.
- 2026-12-03: MM8 native foot borders, arrival markers, departure motion and stacked transition controls pass all declared edges, fresh-process autosave checks and shared-title controls.
- 2026-12-03: MM8 dungeon dialogs use native text/still-image rules and preserve script placement, with visible-door input, rendered picture and fresh-profile continuation controls.
- 2026-12-03: Local regression policy gains a guarded batch/checkpoint runner, required shared-title controls and data-free CI enforcement checks.
- 2026-12-03: MM8 level training preserves the native minute clock and passes finite hall/refusal, shared-week and
  level-ten input checks, three hidden frames and focused sibling controls. Source only.
- 2026-12-03: MM8 native shop transactions and the switchable default-on artifact-service correction pass focused checks
  and ordinary-file continuation. The shared integration checkpoint, full service, campaign, import and installed acceptance remain open.
- 2026-12-03: Owner sets a shared 128 GB SSD budget with no independent development-artifact count caps.
  Codex leads MM8 planning and coordinates Claude lanes, physical resource floors and end-of-round reconciliation.
- 2026-12-03: MM8 authored shop doors, both stock banks, refill boundaries and native-file stock/deadline retention
  pass the shared-runtime checkpoint with declared conditional gates. Relevant MM7 vendor/artifact opt-ins pass enabled.
- 2026-12-03: MM8 native defeat passes both fresh-process continuation routes and the last-lethal-frame save probe.
  Native dead/eradicated portrait bindings fix a real save refusal. Retained revival frames are inspected.
- 2026-12-03: Typed MM8 interface cues, authored outdoor guild/payment controls and completed-cast Paralyze controls
  pass focused three-title checks. Raw native sound IDs and MM6/MM7 cue meanings remain intact.
- 2026-12-03: MM8 native teacher/bank/temple checks and three-process guild purchase continuation pass. Forced native
  status backgrounds fix a captured overlap, with pixel regression and six inspected frames. Ninety focused checks pass.
- 2026-12-03: Native MM8 consumables, stale teacher re-quotes and three-process bank/temple continuation pass central acceptance.
- 2026-12-03: Native MM8 chest input, ordinary-file continuation and original canvas alignment pass central acceptance, closing ITEM-19.
- 2026-12-03: Native spent-decoration restore normalization passes four-state/RNG controls, three fresh processes and inspected full/spent barrel captures.
- 2026-12-03: Native MM8 book pages, spell sources, guild descriptions and Mind Blast impact pass 71 focused controls and seventeen hidden captures; BOOK-02/03 close.
- 2026-12-03: Remaining MM8 travel/actor providers pass the combined 4,085-execution checkpoint, fifteen fresh-process
  phases and native hidden views; conditional deferrals and wider acceptance remain explicit.
- 2026-12-03: MM8 complete numeric dialogue fallback passes bounded red/green and hidden-fixture controls, while CI now checks the HOWTO regression mandate alongside both agent entrypoints.
- 2026-12-03: Actual learned Enslave, allied combat, mutual enslaved-aggressor alliance and strict expiry complete
  COMBAT-06 with 28 focused passes, four negative controls and an inspected hidden frame.
- 2026-12-03: MM8 BOOK-06 closes for all original retained beacon owners after focused, nine-view and three-process checks.
  Explicit larger port-session capacity preserves native output limits and declares its required reader capability.
- 2026-12-03: The regular-suite guard supports serial fresh processes for full game checkpoints, with exact binary-discovered coverage and immutable phase proofs. All 61 policy self-tests pass.
- 2026-12-04: Closed MM8 BOOK-05 with native page/input controls, learned-cast safety, a fresh shared checkpoint and nine verified hidden frames. The unreproduced mixer failure remains open.
- 2026-12-04: Closed MM8 BOOK-08 with three fresh ordinary-file processes covering championship and separate
  reward/claim states, exact overwrite-backup retention and unchanged final-verifier saves. Played matches and
  campaign acquisition remain separate.
- 2026-12-04: Closed MM8 CLASS-05 with native ASCII/caret/overwrite/scroll editing, scoped text ownership, four
  inspected hidden views and a 4,133-execution shared checkpoint; legacy trace compatibility and configured
  deferrals remain explicit.
- 2026-12-04: Closed MM8 CLASS-03 with independent native point-rule matrices, all legal stat refund/cap
  transactions, seven exact-zero first-map allocations, 22 unskipped focused checks and two inspected hidden views.
- 2026-12-04: Closed MM8 CLASS-04 with native skill/grant references, all ordinary optional rows, eight loadouts
  and an authored Dragon recruit/book witness. The initial roster now selects racial pages; 4,150 shared-checkpoint
  executions and two inspected Cleric views pass, with configured deferrals and profile boundaries explicit.
- 2026-12-04: Verified MM8 typed item selection against native endpoints and zero/empty rules, with a real creation
  negative, exact legacy controls and shared regression evidence. Broader ITEM-13 generation/RNG parity stays open.
- 2026-12-04: Reopened MM8 CLASS-04 after native review found mandatory forced enchantments missing from higher
  authored Dragon loadouts. Earlier skill, ordinary-creation and base-Dragon evidence remains valid partial coverage.
- 2026-12-04: Verified MM8 default-on GrayFace S17 with an explicit vanilla route, native generation endpoints
  and forced-mode producers. Re-closed CLASS-04's higher Dragon inventory boundary with ordinary input and
  default-on fresh-process retention. Broader ITEM-13, campaign, native-import and installed acceptance remain open.
- 2026-12-04: Added a resource-gated two-game regression coordinator with exclusive unit checks, shared baseline
  dependencies, atomic result checkpoints and safe cancellation. Specialized save, capture and campaign runners
  remain serialized. Regression cadence and acceptance coverage are unchanged.
- 2026-12-04: MM8 validation planning separates absent behavior, partial native-domain evidence and bounded final
  coverage, with shared journey priorities and guarded compute reuse. No implementation or coverage closure.
- 2026-12-04: Resolved native MM8 chest-choice carry with causal RNG witnesses, finite gold/count/range controls,
  affected fresh-process chest continuation and hidden visual review. Full ITEM-13 and campaign acceptance remain open.
- 2026-12-04: Verified MM8's first bounded input journey through creation, native recruitment, equipment, service,
  casting, ranged combat, portal travel and fresh-process save continuation, with full unit/MM7/MM8 regular backstops.
- 2026-12-04: Extended the MM8 input journey through donation, banking, paid overnight rest and fresh-process
  continuation, with exact overwrite backups, preserved starting saves and seven reviewed native service/rest captures.
- 2026-12-04: Added native MM8 periodic-timer ownership and scheduling with current/parked-map fresh-process proof,
  opening quest/chest reward retention and persistent Atlas launch wiring. Frozen-candidate and installed acceptance
  remain separate delivery gates.
- 2026-12-04: MM8 ordinary first-playtest source gates pass at `b3a104ebb`, including full regression, scoped quality
  and nine fresh-process checks. The whole-app delivery stop is triggered.
- 2026-12-04: Rebuilt all three helpers and Atlas, replaced the complete app at delivery `07e73459b` and verified
  bundle provenance plus unchanged protected owner state after an external snapshot. Native installed UI/save acceptance remains open.
- 2026-12-04: Installed MM8 creation, opening world, inventory and quest-book checks exposed blank pause-menu buttons
  and mismatched shared hit regions. Reopened the first-playtest gate for repair before owner handoff.
- 2026-12-04: Repaired MM8 native pause-menu assets, placement and input regions; 3,511 enabled regression cases,
  scoped quality and three inspected hidden frames pass. Retriggered whole-app delivery before owner play.
- 2026-12-04: Installed and verified repaired whole-app delivery `c18a5a9ff`: native MM8 creation, manual save,
  fresh-process load, continued input and exact quicksave backup pass. Preserved owner data and snapshots, removed
  superseded bundles and paused development at AWAITING_OWNER_PLAYTEST for ordinary New Game play.
- 2026-12-05: Installed passive rolling diagnostics with video disabled and repaired empty-active-character
  observation. Native MM8/MM6 recording-on/off, MM8 live retention and Atlas panel review pass. Final MM7 recording
  checks need Computer Use permission. Delivery remains ARMED and feature development stays paused.
- 2026-12-05: Removed superseded installed, staged and build-output Enroth apps under owner authorization. Retained
  one current app in `/Applications` with its three helpers, protected owner data, compiler caches and safety snapshots.
- 2026-12-05: Completed native MM7 recording-on/off acceptance. All three titles pass the bounded diagnostic checks
  with video disabled. Set MM8 AWAITING_OWNER_PLAYTEST for ordinary New Game and leave feature development paused.
- 2026-12-05: Owner completed the first MM8 opening playtest and resumed development. UI composition, chest exit,
  original Adventurer's Inn layout, Arcomage and creation help now lead the repair priorities.
- 2026-12-05: MM8 playtest repairs pass focused input and hidden visual review. Fortune chest, corpse and bookshelf
  rewards pass fresh-process continuation and once-only claims. Full candidate and whole-app acceptance remain open.
- 2026-12-05: MM8 repair `a2dad4d1a` installed after full guarded regression, source visual/transaction gates and
  bounded native checks for all three rebuilt helpers. Owner saves remain unchanged, obsolete apps are removed,
  and SAVE-20 preview work remains open.
- 2026-12-05: Wrapped the verified MM8 preview batch into the local 0.2 trilogy package. Actual helpers boot with
  the SSD unmounted. MM8 feature work pauses while final native release acceptance awaits desktop unlock.
- 2026-12-05: Installed the local `ECv0.2.0` MM6 alpha and artwork Atlas with separate MM7/MM8 helpers.
  Verified actual helper startup with the SSD unmounted and preserved owner files. Native acceptance awaits desktop unlock.
- 2026-12-06: Published `ECv0.2.0` after three-title offline native launch and quicksave/relaunch checks passed,
  including MM8's real save preview and complete nonvideo diagnostics. Saves are preserved; feature work stays paused.
- 2026-12-06: Published `ECv0.2.0` after three-title offline Atlas launches, native copied-profile quicksave/relaunch
  and complete nonvideo diagnostics passed. Original saves and backups are preserved. Feature development is paused.
- 2026-12-06: Installed `ca9c4464a` with MM6 Arena, horseshoe and two-handed arm repairs, plus default-enabled
  MM6/MM7 horseshoe choices. Automated, hidden visual and fresh-process Arena checks pass. Native checks await unlock.
- 2026-12-06: Closed native acceptance for owner repairs with offline three-title Atlas launches and MM6/MM7
  horseshoe rewards, quicksave and fresh-process reload. Original saves are preserved. Development is paused for play.
- 2026-12-07: Refined the remaining MM6/MM7/MM8 plan from public development and game-validation research,
  with explicit slice exits, early playtest triggers and preserved evidence boundaries. Research only, development paused.
- 2026-12-07: Refined the remaining MM6/MM7/MM8 plan from public development and game-validation research,
  with explicit slice exits, early playtest triggers and preserved evidence boundaries. Research only, development paused.
- 2026-12-08: Documented the isolated MM6 HD rendering experiment and paused Silver Helm Outpost art pilot. Engine changes remain unmerged and uninstalled.
- 2026-12-09: `codex/trilogy-renderer` makes compact sprites, world texture compression, mipmaps and 16x anisotropy
  shared MM6/MM7/MM8 defaults with safe fallbacks, premultiplied shorelines and an optional replacement-pack scale.
  Source only. Build, unit, headless and hidden-GL verification on each title's branch is pending.
- 2026-12-09: The shared renderer candidate passes focused guarded regression and native-data hidden-GPU storage,
  bitmap black/alpha readback and matched-profile timing checks for all three titles. Current title integration is
  pending. Generated artwork remains a separate optional Atlas mod, starting with MM6, with native archives preserved.
- 2026-12-09: Atlas gains an independent, default-off MM6 generated-artwork selector using a separate verified pack
  and the existing save profile. Core renderer upgrades remain active with original artwork. Source verification and
  private pack acceptance remain pending, and no app or original asset archive is replaced.
- 2026-12-09: The MM7 graphics source integration passes the default guarded full regression checkpoint with declared
  optional-feature skips. Renderer history is retained, artwork remains independently optional, and installed apps stay unchanged.
- 2026-12-10: Resumed Claude-owned sprite generation in groups of two or three sheets, writing outputs and review
  artifacts directly to the development SSD. Owner approval remains required before game use.
- 2026-12-10: Paused sprite and texture production at the owner's request after Claude reached its token limit.
  Rendered results and the remaining queue are preserved in the private SSD checkpoint. MM6 status records aggregate
  progress, the bounded remaining request and the source-linked new-session starting steps.
- 2026-12-10: Added the deferred Phase IV Enroth Architect vision, four-phase roadmap and source-linked architectural
  constraints. Documentation only, with no implementation or change to current trilogy priorities.
- 2026-12-10: Installed source-owned `96cf08e84` MM6/MM7 renderer repairs after full guarded default/enabled, hidden GPU,
  map-entry, repeated-process, installed-code identity and headless copied-save checks. Generated artwork stays off;
  original owner data and the MM8 helper are preserved. Old and duplicate staged app bundles are removed. The owner
  explicitly deferred visual testing.
- 2026-12-10: Installed `7863bd8f1` after Opus-assisted MM6/MM7 test grouping and four static-analysis fixes. The
  retained contracts remove 32 New Game setups, eight save writes and four reloads per round; final default/enabled,
  whole-file static, hidden GPU and copied-save gates pass. Owner data, Atlas code and MM8 are preserved, generated
  artwork stays off, and superseded bundles are removed. Visual acceptance remains owner-deferred.
- 2026-12-11: Queued MM6 and MM7 iPad apps as the owner's next project after rendered sprites are finished and
  integrated. Roadmap update only, with implementation deferred.
- 2026-12-11: Installed SSD-local image tools and connected Claude to a bounded nine-sample GPU comparison.
  The first Draw Things sample completes. Recorded the owner-authorized uncapped memory policy and Desktop resumption.
- 2026-12-11: Completed all nine Claude-invoked SSD-local FLUX samples across three M2 GPU renderers, with unchanged
  prompts per subject, private receipts and a comparison gallery. Updated the wiki for Claude app continuation.
- 2026-12-11: Rendered a local MFLUX FLUX.2 Klein reference edit of the Minotaur, Death Knight and female barbarian,
  conditioned directly on the original sprites. The owner rates it best of all attempts. Recorded the exact method.
- 2026-12-11: Started a token-free local MFLUX reference-edit pass over every canonical MM6 sprite and texture, with
  native masks, halo removal, colour matching and seamless texture wrapping. Effects keep a plain upscale.
- 2026-12-11: Moved the trilogy reference-edit render to 16-core CPU job arrays on the Notre Dame CRC cluster, with
  token-free MM7 and MM8 inventories decoded from the game archives and one review board per game.
- 2026-12-11: Reviewed every finished MM6 reference-edit frame against its original with Claude subagents, then
  submitted the 900 failed or missing frames to CRC as single-frame tasks with view-aware, per-frame prompts.
- 2026-12-12: Reconciled Codex checkout documentation, separated historical MM8 foundation notes from current
  installed/source evidence, and recorded the owner's post-cleanup MM8 ten-item development rounds.
- 2026-12-12: Accepted the first ten resumed MM8 contracts: native paid-ore continuation, horseshoe choices,
  vendor refresh and isolated Atlas controls, with focused regression, fresh-process and hidden UI evidence.
- 2026-12-12: Completed follow-up Codex checkout documentation cleanup, removed remaining obsolete SSD limits and
  recorded the unaccepted MM8 candidate and retained lanes for a later owner-directed restart.
- 2026-12-12: Owner resumes MM8 for 100 additional completed outcomes in ten-outcome rounds, minimum affected
  checks at each round boundary and full regression only after the hundredth outcome. Carryover is counted separately.
- 2026-12-12: Accepted outcomes1–10 of the new MM8 hundred-outcome task: native artifact ledgers and durable stash,
  with guarded focused controls, disabled-save/re-enable continuation and reviewed hidden UI. Full regression stays
  deferred to outcome 100. Earlier carryover receives no new-task credit.
- 2026-12-12: Accepted outcomes11–20: two-tier MM8 Dragoon source and fresh-file contracts plus complete bounty
  quote/session fencing. Focused checks and reviewed hidden class UI pass. Story-candidate policy and installed
  acceptance remain open, with full regression deferred to outcome 100.
- 2026-12-12: Accepted outcomes21–30: native composite/travel-scroll contracts, optional retained portraits and armor,
  and default-on drowning resistance. All 28 focused checks and 15 fresh-process phases pass with reviewed hidden
  portraits and launcher checks. Broader travel/buff families, effective session-panel status and installed acceptance
  remain open; full regression stays deferred to outcome 100.
- 2026-12-12: Accepted outcomes31–40: native chest/trap, paid training and item/spell continuation contracts.
  All 25 focused checks and 15 fresh-process phases pass, including the fifth-position projectile repair.
  Complete catalogues and installed acceptance remain open, with full regression deferred to outcome 100.
- 2026-12-12: Accepted outcomes41–50: native combat/item/stat-info, door/event, portal and buff contracts.
  All 21 focused checks and nine fresh-process phases pass with four reviewed hidden frames. Encoded skill endpoints,
  broader catalogues and installed acceptance remain open. Full regression remains deferred to outcome 100.
- 2026-12-12: Accepted outcomes51–60: native equipment/targeting/age, paid transport, duration, spell/light and
  incapacitated-shop contracts. All 19 focused checks, five fresh-process phases and six reviewed duration frames pass.
  Broader catalogues and installed acceptance remain open, with full regression deferred to outcome 100.
- 2026-12-12: Accepted outcomes61–70: native artifact/action/travel/projectile and effective mod-status contracts.
  All 27 focused checks and six fresh-process phases pass with eight reviewed final hidden frames. Natural casters,
  heard audio, broader catalogues and installed acceptance remain open. Full regression remains deferred to outcome 100.
- 2026-12-12: MM8 outcomes 71–80 pass focused, fresh-process and hidden-world gates. Native passive effects,
  event recipients, defeat callbacks, missiles and bounded data repairs are accepted at their named scope.
- 2026-12-12: MM8 outcomes 81–90 pass focused, fresh-file and hidden-frame gates, covering native combat/input,
  settled loading during turn movement and bounded quest/data owners. Broader campaign and guard/month scope remain.
- 2026-12-12: All MM6 reference-edit re-renders are imported and the MM6 board gains Quick review and Animation
  theatre for owner review. Monster tiers share frames by palette in all three games, so approved renders get a
  token-free tier recolour. The 128 GB SSD budget is gone from the wiki, and the README reflects all three titles.
- 2026-12-12: Reconciled Codex checkout documentation, separated historical MM8 foundation notes from current
  installed/source evidence, and recorded the owner's post-cleanup MM8 ten-item development rounds.
- 2026-12-12: Claude reviewed the 900 MM6 re-renders and all MM7 reference-edit frames, labelling every frame, and
  sent the failures to CRC one frame at a time with fresh seeds. Technical MM7 textures get a plain upscale instead.
- 2026-12-12: Completed follow-up Codex checkout documentation cleanup, removed remaining obsolete SSD limits and
  recorded the unaccepted MM8 candidate and retained lanes for a later owner-directed restart.
- 2026-12-12: Claude's art review covers every non-effect MM6, MM7 and MM8 reference-edit frame with a label, after
  up to three single-frame redraws of each failure. 86 MM6, 3 MM7 and 22 MM8 frames still fail and wait for owner
  review.
- 2026-12-12: After the owner rejected MM6 dead sprites, a strict review of every MM6 dying and dead frame replaced
  the whole death sequences of 41 of 59 monsters with plain upscales of the originals.
- 2026-12-12: The 67 MM6 frames still failing after three redraws became plain upscales, and Animation theatre hides
  creatures the owner already approved.
- 2026-12-12: At the owner's choice, MM6 WARN frames and the front walk and attack animations the owner rejected became
  plain upscales, because frame-by-frame redraws drifted in design across a walk cycle.
- 2026-12-12: Owner decision: every creature and decoration animation frame in MM6, MM7 and MM8 is a plain upscale,
  and each creature's main still keeps its reference-edit redraw. Sets the owner had already approved stay as they are.
- 2026-12-12: The MM6 animation sets the owner had approved became plain upscales too, at the owner's request.
- 2026-12-12: Plain upscales are approved automatically on all three boards, and Quick review shows only rendered frames.
- 2026-12-12: The monster right-click portrait and chest trap spell spawns size 4x Upscale sprites correctly, and the
  installed Atlas carries MM6 and MM7 helpers with that fix.
- 2026-12-13: MM8 100 bounded outcomes complete at runtime source `d1c79e47c` with final guarded full-title/unit
  regression and enabled builtin/armor complements. Temporary MM8 lanes are archived and reconciled. Campaign,
  original imports and installed delivery remain separate.
- 2026-12-14: Installed the verified local MM6 plain-upscale pack, Atlas artwork fallback and self-explaining diagnostics,
  after headless regression, hidden-render, copied-save and size checks. Original profiles and sibling helpers are preserved.
- 2026-12-16: Move all four active checkouts and shared Git data onto the SSD, preserving original-path links,
  local branches, private files and unfinished HD work. Verify copied content and Git integrity. Installed app
  and local supporting data remain unchanged.
- 2026-12-16: The natural MM8 temple-book journey passes three fresh processes through puzzle/chest acquisition,
  retained return, one quest reward, earned paid training and final no-repeat reload. Native falling-room Perception
  mechanics and reviewed hidden highlight phases pass. Frozen-candidate regression and installed delivery remain.
- 2026-12-16: MM8 native and optional upscale temple journeys, retained scale controls and full shared regression
  pass. The installed helper replacement passes headless startup and copied owner-save load checks, preserves
  ordinary owner files and removes superseded full app bundles. Full campaign and owner play remain separate.
- 2026-12-16: Adopt owner-directed MM8 warped campaign checkpoints. The early letter handoff and two paid earned
  levels pass four fresh processes, refusal/service controls and hidden retained capture with native scripts.
  Installed helper and ordinary owner profiles remain unchanged by the test-only extension.
- 2026-12-16, by Codex: MM8's new warp campaign round verifies 250 distinct actions, including native quest handoffs,
  earned level-9 retention, services, inactive owners and five saved combat/loot journeys. One initialized game learns
  the available spell sources and casts all 111 usable spells. Stale house-topic completion rewards and Harm's long
  original sprite-prefix lookup are repaired. Frozen source `db40d4dbb` passes full units, MM8/MM7 regular regression,
  17 enabled MM8 complements and 78 fresh-process campaign/transaction/backstop phases, with declared reference and
  optional MM7 skips. Static analysis and hidden retained captures pass; source, plans and saves remain on the SSD.
- 2026-12-16: Prepare independent MM8 optional artwork controls with title-owned manifest validation and an actual
  helper-capability gate. Retain generated artwork and verify local MM6/MM7 upscale packs. MM8 pack production
  and compatible-helper delivery remain separate.
- 2026-12-16: Prepare independent optional UI-pack validation and render-scale helper gating in Atlas, retaining
  legacy sprite/world pack launches. Runtime and hidden-render acceptance remain required before installed delivery.
- 2026-12-16: Repair MM6 Abandoned Temple secret-door ramp and doorway clearance using native MM6 collision rules.
  Real-map walking/jump, blocking, dungeon/fall and MM7 controls pass. Combined installed delivery remains pending.
- 2026-12-16: Installed the verified MM6 `cfb68cfb6` temple movement repair after source-bound regression,
  copied-owner save/reload and native startup checks. Protected owner state and MM7 are preserved. Ordinary owner retest remains open.
- 2026-12-17, by Codex: MM8's systems-first round verifies 240 new systems outcomes and ten earned quest transactions
  through batched input matrices and five fresh-process continuations. Frozen source `7ebcf5b92` passes full units,
  MM8/MM7 regular regression, 17 enabled MM8 complements, scoped static analysis and hidden captures, with declared
  reference/optional skips. Verified saves, plans and evidence remain on the SSD. Temporary lanes are reconciled.
- 2026-12-17: MM8 fixed-checklist read-only reconciliation accepts existing narrow evidence and records current accounting, without runtime edits or new gameplay execution.
- 2026-12-17: MM8 native-owner and save-boundary source checkpoint supports sixteen fixed requirements with native
  inventory/NPC ownership, Inn/vendor transactions, save/refusal continuation and title-correct trace refusal.
  Guarded cross-title regression, enabled MM8 complements, current fresh-process gates and scoped static checks pass.
- 2026-12-17: Delivered Atlas optional plain-upscale controls for all three games with repaired MM6 and the verified
  MM8 sprite-scale helper, preserving the installed MM7 runtime, owner files, native data, pack bytes and artwork
  selections. Shared regression, hidden comparisons, copied-profile and installed startup gates pass. Generated art
  remains retained. UI renderer delivery remains separate. Superseded and staged full app bundles are removed.
- 2026-12-18: MM8 next-session planning saves a systems-first queue of 100 open fixed requirements, exact resume
  cursor and verified prior evidence/save locators. The census stays 260/660 checked and 400 open. No runtime edits
  or new gameplay tests occur during preparation.
- 2026-12-19 UTC: Current MM8 source8468b48ab is installed in the rebuilt trilogy Atlas after full guarded checks,
  native profile/campaign gates, original/upscaled copied-save rendering and installed headless/Play-route checks.
  Protected saves/recordings remain exact. The next100-requirement plan remains unstarted.
- 2026-12-19 UTC: Current playtest Atlas replaces the installed bundle with rebuilt MM7/MM8 and retained MM6 temple
  repair. Full guarded candidates, copied saves, installed headless checks and hidden Play routing pass. A verified
  local MM7 artwork-path migration preserves all other effective settings and protected saves/recordings.
- 2026-12-20: Resume the MM8 systems-first 200-requirement objective and verify the first native class-domain batch with focused controls and hidden capture.
- 2026-12-20: Close MM8 CLASS-01 with the complete selected native family/form census. Growth and real kill/Learning matrices pass at their bounded scope.
- 2026-12-20: Close MM8 CLASS-07 with complete native XP/Learning, terminal-position, training fee/time, refusal and point-band consumer evidence.
- 2026-12-20: Reopen MM8 CLASS-07 after finding a signed32 kill-XP reset. Native signed64/cap repair passes red/green and focused sibling XP checks. Full checkpoint remains pending.
- 2026-12-20: Reclose MM8 CLASS-07 after native high-XP repair and frozen full unit, three-title regular and enabled-MM8 checks pass.
- 2026-12-20: Close MM8 CLASS-06 with native growth/floor/age, actual item/rest consumers and regeneration evidence. Hidden growth capture and focused checks pass.
- 2026-12-20: Close MM8 CLASS-08 after native teacher, quest-door, mastery and membership prerequisite census with focused input, static analysis and a hidden offer frame.
- 2026-12-20: Repair native MM8 zero-resistance damage saves against original instructions after actual high-Luck hits reproduce64-to4 reduction. Focused all-form hit/basic-attack controls pass.
- 2026-12-20: Frozen MM8 damage repair71c84de9c passes the full unit, three-title regular and enabled-MM8 checkpoint. Four accepted class requirements retain current executed proof.
- 2026-12-20: Close MM8 CLASS-11 after all-form innate damage effects, primary attacks, condition saves, regeneration absence and native ability eligibility pass source-bound checks.
- 2026-12-20: Close MM8 CLASS-12 with independent native family consumers, actual retained-body and class-artifact input, item ownership conservation and all-form consumable reactions.
- 2026-12-20: Close MM8 CLASS-14 with all-form current/maximum vitals across actual travel, rest and combat defeat, then fresh-process save/load and immediate equipped-item derived values.
- 2026-12-20: Close MM8 CLASS-16 with all-form metadata/eligibility/help/book input and fresh saved progression, retained historical learning and actual paid skill-rank continuation.
- 2026-12-20: Close MM8 COMBAT-01 with native slaying repair, one-game physical/wand consumers, unused Blaster disposition and full shared damage integration.
- 2026-12-20: Close MM8 COMBAT-02 with original hit, armor, evasion and projectile-range repairs, finite defense consumers and affected runtime integration.
- 2026-12-20: Close MM8 COMBAT-03 with one-game action, recovery, movement and targeting-interruption matrices, retaining unchanged runtime integration evidence.
- 2026-12-20: Close MM8 COMBAT-04 with all-position participation matrices and repair incapable queue filtering before initiative sorting.
- 2026-12-20: Close MM8 COMBAT-09 and COMBAT-10 with finite condition, cure, protection and lifecycle consumers, retaining unchanged full integration evidence.
- 2026-12-20: Restore MM8 native second-Gem selector47 through generation and active saved actor admission, with affected integration and fresh-file continuation.
- 2026-12-20: Closed MM8 native item catalog acceptance with separate base/live overlays, complete family matrices, selector29 fallback repair and fresh restored-selector consumers.
- 2026-12-20: Closed MM8 item role and mutation ownership acceptance with complete positive/opaque carrier matrices, native whole-record mutation endpoints and unchanged actual-input/file witnesses.
- 2026-12-20: Closed MM8 item transfer input acceptance across occupied portraits, inactive inspection, ground cursor conflicts and refused grid placement recovery, preserving whole native owners.
- 2026-12-20: Closed MM8 native equipment legality across type/skill families, class-legal hand/mastery combinations and six-ring ownership/capacity inputs, with explicit unreachable-prerequisite dispositions.
- 2026-12-20: Added one-game MM8 item-state specialist and untrained inspection matrices, preserving whole records through actual repair and functional re-equipping while leaving harmful/Relic acceptance open.
- 2026-12-20: MM8 native artifact/Relic attributes gain title-owned flat, independent and half-skill pools with actual equipment and fresh-file controls. Full affected integration passes. Remaining item-state recovery and complete effect catalogues stay open.
- 2026-12-20: MM8 ITEM-08 closes ordinary/Special item-state and repair/expiry recovery with actual Relic repair, character curse removal, opaque ownership and functional consumers. The active goal reaches twenty of 200.
- 2026-12-20: Integrate parallel MM8 item systems, repair native Club/recovery/world artifact boundaries and close ITEM-09 through ITEM-11.
- 2026-12-20: Reconcile MM8 native artifact reservations and mod-collected history against unchanged executed consumers, closing ITEM-15.
- 2026-12-20: Close MM8 ITEM-17 save/refusal conservation by unchanged evidence composition and ITEM-18 with the original authored no-floor disposition.
- 2026-12-20: Close MM8 item provenance, repeated loot and chest transaction/refill requirements after native repairs and shared/file checkpoints.
- 2026-12-20: Close MM8 finite item generation and native bookshelf delivery after integrated endpoint, stock and original-source matrices.
- 2026-12-20: Add MM8 finite native spell-mastery resource and staged-recovery input coverage with one initialized game.
- 2026-12-20: Close MM8 native mastery resources and cancellation/queue conservation after shared runtime repairs and current file continuation.
- 2026-12-20: Close MM8 summon caps, retained ownership and paired pet file continuation after focused actor and item integration.
- 2026-12-20: Close MM8 item-effect, buff transaction, protected healing/control and travel contracts after the combined native-source and additional-character save checkpoint.
- 2026-12-20: Close MM8 typed buff lifecycle and actor acquisition after the combined native producer, projectile and additional-character source-save checkpoint.
- 2026-12-20: Close MM8 Fire and Air school contracts by finite source/effect and shared-file composition after one initialized focused remainder, without another full suite.
- 2026-12-20: Accept five MM8 school contracts by finite source/consumer and typed-file composition after two focused test-only appendices, reaching 48 additional fixed requirements.
- 2026-12-20: Accept seven MM8 native combat and complete-spell contracts after the combined checkpoint and actual
  turn-travel save refusal, reaching 55 additional fixed requirements.
- 2026-12-20: Set the active MM8 full rebuild/regression cadence to 25 additional fixed requirements at the owner's direction.
- 2026-12-20: Accept MM8 dialogue and three-mode RAM parking by current focused/source composition, reaching 57 additional fixed requirements.
- 2026-12-20: Reconcile retained-native-record and party lifecycle evidence, reaching59additional fixed MM8 requirements without new gameplay or builds.
- 2026-12-20: Accept finite MM8 monster programs and target-count dispositions with the current one-game source matrix, reaching60additional fixed requirements.
- 2026-12-20: Owner caps the active MM8 round at100total additional requirements, with60accepted and40remaining, and continues restricted Opus5.5 source/docs lanes.
- 2026-12-20: Accept five MM8 systems contracts after native projectile retirement repair and finite refill, NPC, stock and teacher reviews, reaching65of100.
- 2026-12-20: Reconcile eight MM8 pack, identity, resource, event-absence and inactive-inspection contracts, reaching73of100 with exact source-labelled evidence.
- 2026-12-20: Accept six MM8 native service and startup lifecycle contracts, reaching79of100 with guarded probes and source-labelled composition.
- 2026-12-21: MM8 reaches eighty of the owner-capped hundred. Native book surfaces reconcile and the original recruit
  provider/floor fixtures pass. The full checkpoint is now due before further acceptance.
- 2026-12-21: The MM8 full eighty-item checkpoint passes. Whole promotion, timer ownership, shifted date operands and
  callback RNG/state composition bring the round to eighty-four of the owner-capped hundred.
- 2026-12-21: MM8 reaches ninety-two of the owner-capped hundred. Joined custom state, paid receipts, eight-family
  promotion conservation and finite data/world/service progression compose with passing native-owner probes.
- 2026-12-21: MM8 reaches ninety-nine of the owner-capped hundred through complete world ownership, native byte banks,
  equipment, one-game creation choices and a tested portable-path repair. The created-family file journey is last.
- 2026-12-21: MM8 reaches exactly one hundred additional whole requirements, with all seven created-family training,
  promotion and fresh-file journeys passing. The fixed census is360/660 checked and300 open; final validation follows.
- 2026-12-21: MM8's owner-capped hundred-item source round passes its final 4,015-case checkpoint and preserves
  declared skips. Temporary lanes are consolidated with verified SSD archives; development stops at 100.
- 2026-12-21: Owner resumes MM8 for200further fixed requirements from360checked, with systems first,
  representative headless captures per work area, SSD checkpoints and twenty-five-item full validation cadence.
- 2026-12-21: MM8 next-200 round reaches 4 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-15, GF-O10, GF-O11, GF-H7. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 5 accepted whole requirements. Focused and retained source-bound
  evidence closes SERVICE-04. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 9 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M22, GF-E4, GF-S20, GF-O39. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 10 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-O25. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 14 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M9, GF-M10, GF-M11, GF-M26. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 16 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-S5, GF-S8. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 17 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-O33. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 20 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-S22, GF-K2, GF-S11. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 21 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M29. The next full checkpoint remains 25.
- 2026-12-21: Owner-authorized runtime assets, recordings and generated-art exports move to verified SSD storage.
  Installed Atlas and live profiles remain unchanged. Compatibility links retain the launch paths.
- 2026-12-21: MM8 next-200 round reaches 25 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-E7, GF-K1, GF-H1, GF-M28. The next full checkpoint remains 25.
- 2026-12-21: MM8 next-200 round reaches 29 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-S24, GF-E1, GF-E11, GF-M43. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 33 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M13, GF-M1, GF-S6, GF-E3. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 40 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-O6, GF-M39, GF-M12, GF-M40, GF-E13, GF-E2, GF-M34. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 42 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-D9, GF-D10. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 44 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-O31, GF-S21. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 46 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-E8, GF-M32. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 50 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M7, GF-M6, GF-S1, FORTUNE-14. The next full checkpoint remains 50.
- 2026-12-21: MM8 next-200 round reaches 57 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-D14, FORTUNE-15, FORTUNE-16, FORTUNE-01, REWARD-14, MINO-04, GF-E18. The next full checkpoint remains 75.
- 2026-12-21: MM8 next-200 round reaches 59 accepted whole requirements. Focused and retained source-bound
  evidence closes MINO-11, MINO-12. The next full checkpoint remains 75.
- 2026-12-21: MM8 next-200 round reaches 60 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-O30. The next full checkpoint remains 75.
- 2026-12-21: MM8 next-200 round reaches 65 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-D12, GF-E12, GF-S30, FORTUNE-09, FORTUNE-17. The next full checkpoint remains 75.
- 2026-12-21: MM8 next-200 round reaches 75 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M30, GF-O20, GF-E6, GF-M31, GF-S3, GF-S19, GF-S23, GF-S26, GF-O37, FORTUNE-04. The next full checkpoint remains 75.
- 2026-12-21: MM8 next-200 round reaches 77 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M2, FORTUNE-18. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 78 accepted whole requirements. Focused and retained source-bound
  evidence closes DRAGOON-03. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 80 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-E9, GF-D18. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 88 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-D1, GF-D16, GF-D17, GF-S2, GF-S25, GF-E22, FORTUNE-07, BOOT-09. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 92 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-D2, GF-D11, GF-D15, FORTUNE-03. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 93 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-17. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 94 accepted whole requirements. Focused and retained source-bound
  evidence closes CUSTOM-20. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 96 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-09, EVT-19. The next full checkpoint remains 100.
- 2026-12-21: MM8 next-200 round reaches 99 accepted whole requirements. Focused and retained source-bound
  evidence closes CUSTOM-18, WORLD-19, UI-09. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 100 accepted whole requirements. Focused and retained source-bound
  evidence closes UI-08. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 102 accepted whole requirements. Focused and retained source-bound
  evidence closes UI-14, MEDIA-07. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 103 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-18. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 105 accepted whole requirements. Focused and retained source-bound
  evidence closes FORTUNE-12, FORTUNE-13. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 106 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-15. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 107 accepted whole requirements. Focused and retained source-bound
  evidence closes MOD-13. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 109 accepted whole requirements. Focused and retained source-bound
  evidence closes GF-M41, MOD-11. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 112 accepted whole requirements. Focused and retained source-bound
  evidence closes REWARD-13, REWARD-16, FORTUNE-10. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 113 accepted whole requirements. Focused and retained source-bound
  evidence closes FORTUNE-11. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 115 accepted whole requirements. Focused and retained source-bound
  evidence closes BOOK-10, CUSTOM-17. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 120 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-03, REWARD-04, REWARD-15, MINO-01, MINO-13. The next full checkpoint remains 121.
- 2026-12-21: MM8 next-200 round reaches 122 accepted whole requirements. Focused and retained source-bound
  evidence closes REWARD-11, REWARD-12. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 125 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-20, SAVE-11, SAVE-12. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 126 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-04. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 129 accepted whole requirements. Focused and retained source-bound
  evidence closes SERVICE-16, WORLD-07, EVT-10. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 130 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-11. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 131 accepted whole requirements. Focused and retained source-bound
  evidence closes INN-02. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 132 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-06. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 133 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-22. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 134 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-06. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 136 accepted whole requirements. Focused and retained source-bound
  evidence closes UI-05, EVT-18. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 137 accepted whole requirements. Focused and retained source-bound
  evidence closes MEDIA-03. The next full checkpoint remains 145.
- 2026-12-21: MM8 next-200 round reaches 148 accepted whole requirements. Focused and retained source-bound
  evidence closes WORLD-05, WORLD-20, SERVICE-06, CUSTOM-07, CUSTOM-04, MEDIA-05, UI-06, MOD-14, SERVICE-11, WORLD-10, EVT-05. The next full checkpoint remains 162.
- 2026-12-21: MM8 next-200 round reaches 162 accepted whole requirements. Focused and retained source-bound
  evidence closes EVT-01, EVT-02, EVT-16, CAMPAIGN-02, CAMPAIGN-04, CAMPAIGN-05, MEDIA-01, WORLD-01, WORLD-02, WORLD-03, CUSTOM-41, SAVE-13, SAVE-21, DATA-13. The next full checkpoint remains 162.
- 2026-12-21: Owner-authorized runtime assets, recordings and generated-art exports move to verified SSD storage.
  Installed Atlas and live profiles remain unchanged. Compatibility links retain the launch paths.
- 2026-12-23 — The [Atlas creation budget](mods-and-atlas.md#character-creation-bonus-point-mod) adds independent MM6, MM7 and MM8 launch choices under B83.
- 2026-12-23: MM6, MM7 and MM8 share one save slot rule and retain unreadable saves in `quarantined-saves` with a
  notice. Valid backups load and are never hidden. Atlas reports retained saves of all three games.
- 2026-12-23: Save writes that share a profile take turns on a folder lock, oversized saves are retained instead of
  blocking their slot, and the Load menu and F9 use the file loadGame loads.
- 2026-12-24: The final local MM8 run accepts 91 requirements at once, bringing the checklist to 613 of 651. Full
  suites, campaign chains, launcher checks and red runs back each row.
- 2026-12-24: Round 4 review fixes land on the MM8 tree. Saves keep their previous copy when another program changes
  the backup mid-write, a decompressed buffer survives a failed shrink, and an older MM7 save hands over Telepathy
  treasure it already rolled.
- 2026-12-24: The history scan for game data skips submodule entries. MM8's save and load panels no longer draw the
  pause menu's hovered label, and composition captures allow only the control overlaps MM8 itself has.
- 2026-12-24: The finishing local MM8 run accepts UI-10, bringing the checklist to 614 of 651.
- 2026-12-24: Accept seven GrayFace platform-replacement and patch-only rows as not applicable on the owner's sign-off, closing the GrayFace ledger (GF-10).
- 2026-12-24: Accept FUTURE-01, the optional creation budget bounded at 10 to 200 points per created character.
- 2026-12-24: Install the ECv0.3.0 Atlas with rebuilt MM6, MM7 and MM8 helpers and upscaled artwork on by default. Staged and installed identity checks pass.
- 2026-12-24: `master` becomes the single base branch at ECv0.3.0. The workflow docs describe the orchestrator and CRC model, and `tools/check_staged_atlas.sh` checks an Atlas.
- 2026-12-25: MM8 picks each outdoor map's native sky, rests the roster outside the party at dawn and plays native terrain footsteps.
- 2026-12-25: ECv0.3.1 patch release, MM8 play-test fixes checked against MM8-Rel.exe, with the Atlas and all three helpers at 0.3.1.
- 2026-12-25: Install the ECv0.3.1 Atlas with rebuilt MM6, MM7 and MM8 helpers. Staged and installed identity checks pass.
- 2026-12-28: Publish and install ECv0.3.2 with MM6 turn indicators, scrolls, guild refresh and doorway repaired. Saves and backups verified unchanged.
