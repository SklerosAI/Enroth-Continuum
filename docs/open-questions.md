# Open questions

Open questions and known bugs across MM6, MM7 and MM8, grouped by title and area.

Each item names a source file or test where one exists. Remove an item when its fix or answer lands, and say where.
The open GrayFace MM6 backlog is tracked in [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md) and
summarised in [MM6 campaign status](mm6-campaign-status.md), so it is not repeated here.
The [remaining-work plan](remaining-work-plan.md) orders research, player feedback and acceptance after authorization.
The December 12–13 MM8 100-outcome source milestone is complete. [MM8 status](mm8-status.md) owns its accepted
scope and the remaining campaign, compatibility and delivery gates.
The [remaining-work plan](remaining-work-plan.md) orders these questions without treating every uncertainty as a
confirmed defect. The 2026-12-07 revision is planning only and leaves development paused.

## MM6: high priority

The source repairs for the 2026-12-06 Arena, horseshoe and two-handed hand-layering reports are included in the
installed `7863bd8f1` helper replacement. December 10 headless copied-owner save checks pass, with generated
artwork off. Native save/relaunch evidence remains historical December 6 evidence; the owner will do visual testing later.
See [MM6 campaign status](mm6-campaign-status.md#december-6-owner-repair-installation). MM6 and MM7 horseshoe choices
are enabled by default, with the original immediate 2-point behavior when disabled.
[MM8 support](mm8-mods-and-custom-characters.md) remains planned only. Broader ordinary owner acceptance stays open. Development remains paused for owner play.

- **Owner replacement retest.** Earlier replacement `e824e1bae` repaired chest transfers and reopening, inventory
  swaps, house-exit audio, hanging-decoration collision and remappable scroll flight. Broad campaign
  evidence belongs to historical builds. The replacement passes focused interaction, equipment, save and startup checks.
  Ordinary owner retesting remains open, alongside heard media and extended play.
  See [playthrough go/no-go](mm6-playthrough-go-no-go.md).

- **Owner repair acceptance.** Armor layering, creation colors and a reproduced alchemy save refusal have source
  repairs and focused positive/negative controls. The replacement is installed, and the owner's original unsaved
  inventory cannot be reconstructed. Ordinary owner acceptance remains open.
- **Creation budget control.** The owner confirmed vanilla 50 shared MM6 points. Refunds follow native class
  baselines and can raise the remainder above 50. A configurable budget remains planned separately.

## MM6: campaign and gates

- **Owner sessions.** The working gate needs visible owner play beyond New Sorpigal: travel, a later dungeon, chain
  checkpoints and the ending.

The bounded save-path review found no uncaught ordinary-save crash. V5 representation refusals retry v7, and final
failures return a menu refusal. Source `ddba49b22` repairs missing v7 generated NPC and gameplay RNG owners. A real
in-flight bolt survives menu Save and Load with ordinary damage, one impact and no extra mana charge. Legacy v7
codec/slot controls remain accepted, including an actual old-v7 menu-load continuation. Final common-artifact gates and
installation pass. See [save format](mm6-save-format.md) and [campaign status](mm6-campaign-status.md).

## MM6: rules and combat

- **Oracle's wall.** On every entry the Oracle's script sends the wall in front of her (door 2) back into place, and it
  slides slowly, so Space reaches her only while it is still open. Which trigger runs that event, and whether MM6.exe
  keeps a moving door's progress across visits, are not traced. The chain steps on her plate first.
- **Chain runs depend on the autosave.** For the same saves and binary, C7 played out differently with and without an
  `autosave.ec6` in the profile: different hit points at the end, and a party member asleep only with it. The extra
  Load-menu row makes `loadMM6CampaignChainSlot` run more frames before play, and those frames can draw from the
  gameplay RNG after loading. The serialized RNG matches at load, so no missing restoration is shown. The difference
  is fixture timing until the same pre-input point is compared. Fresh and resumed runs both keep an autosave.
- **Event item removal.** A retried event that skips its `ForPartyMember` step takes items from the active member
  only, as MM6.exe's default target does (0x43C87C). MM6.exe's subtraction routine itself was not traced, the port
  relies on `planEventItemRemoval`.

## MM6: media and UI

- **Generated artwork, paused again.** Held frame corrections, remaining texture generation and final color, pose,
  transparency and pack acceptance remain open. The owner pauses the December 11 retry round after the weekly token
  allowance is exhausted. The next intended step is the audit's eight high-priority retry items after local native
  comparison, one image-generation call per item. One separate bat candidate exists. Clarify the owner's expected
  Claude rendering backend before more dispatch. The [artwork checkpoint](mm6-campaign-status.md#artwork-production-checkpoint)
  owns counts and private evidence pointers. Raw generation does not imply owner-approved game use.
  The separately authorized [local GPU comparison](mm6-local-image-tools.md) completes all nine neutral samples,
  with no artificial memory cap. It does not close animation QA or resume the wider queue. Read its saved receipts
  before dispatching from another Claude session.

- **Interaction latency.** The owner notes a pause when opening chests, doors and dungeons during concurrent
  development work. No independent performance defect is isolated. Recheck normal play without active builds before
  changing interaction or save policy. See [chest interaction](../src/Engine/Objects/Chest.cpp) and
  [game actions](../src/Application/Game.cpp).

- **Headless mixer crash.** A December 3 shared checkpoint stops in OpenAL's background mixer during
  `MM6SkillAudit.EveryExpertTeacherUsesRankFourAndItsNativeFeeThroughNpcTopics`. The exact case passes three
  fresh-process replays, and the later full MM6 regular suite passes in four serial processes. The cause remains
  unresolved. Capture the first fault's original PC/registers and source/queue lifetime if it recurs before changing
  audio ownership. No mixer repair or long-lived-process acceptance is claimed. See the
  [teacher fixture](../test/Bin/GameTest/GameTests_MM6SkillAudit.cpp).

- **Luck-well portrait sparkle.** The owner reports the New Sorpigal +2 Luck drink succeeds without the portrait
  sparkle on 2026-11-30. The stat gain is correct. Native event-write feedback includes a sparkle, but the current
  shared `PlayAwardSound_Anim97_Face` path reaches the MM7 animation helper, which disables drawing for MM6.
  Connect this feedback to MM6's native screen overlays and verify successful versus ineligible drinks separately.
  See [event feedback](../src/Engine/Evt/EvtVariables.cpp) and [portrait overlays](mm6-media-and-ui.md#screen-overlays).

- **Native keyboard selection.** The well's visible-water selection is fixed. The broader shared NPC and door policy
  differs from MM6.exe's first-sample-per-PID central-strip collector and depth/PID ordering at 0x45B8A0. No specific
  wrong NPC interaction is established. Audit that ordering separately before claiming full native input fidelity.

## MM6: static differences without a seen symptom

Each was found by reading source or test logs, and no player has seen a symptom. None is scheduled until one shows.

- **Event casts of spells 4, 18, 34 and 94.** These still throw (`mm6::isVerifiedEventSpell`). The combat lane found
  them only in the scripts of `lwspiral` and `zdwj2`, which no map loads. Left refused until a loaded script casts one.
- **Landing flag after a jump or flight.** MM6.exe sets flag 0x100 when the Jump spell is cast (0x42497E) or a
  flight ends (0x465B00), and only a fall of more than 512 clears it, so it can spare a later long fall. The port
  clears it on any landing. Indoors the port keeps the shared landing, MM6.exe's indoor move isn't traced beyond its
  damage loop (0x463BEC), which matches.
- **Indoor floor lookup.** `BLV_GetFloorLevel`'s -29000 for a floor portal and -30000 for no face match MM6.exe
  (0x45DD10, 0x45E21A). MM6.exe collects up to 50 faces and doesn't skip ethereal floors, the port stops at 5 and skips
  them. Sector floor lists in `d02.blv` (32), `cd1.blv` (1) and `pyramid.blv` (3) hold ethereal floors.
- **Quick-cast target pick.** MM6.exe's pick 0x42A430, called from 0x422700 with depth 5120 and flag 1, walks the
  screen's object buffer, skips monsters in AI states 4, 5 and 11, and with the flag keeps only monsters whose own
  hostility byte (actor offset 62) is set. It has no undead filter. The port's flag tests MM7's relation instead. A
  throwaway test that quick-cast Static Charge with a peaceful peasant (monster 121) nearer than a hostile monster hit
  the peasant, also with the pick reading the byte, so the cause lies elsewhere and is untraced.
- **Enchant Item strength.** Enchant Item's bonus strength assumes the strength table is indexed from treasure level 1,
  as the item generator (0x448790) indexes it.
- **Guild learn speech.** Ordinary guild learning follows MM6.exe's spell-guild (0x49B790) and skill-guild (0x49C420)
  routines. The generic client-click learn branch at 0x4A4D09, with speech 78, has no known player route. See
  [houses and services](mm6-houses-and-services.md).
- **Event variable 18.** A `d17` script command adds to event variable 18, which the port logs as unsupported. The
  side-quests lane read MM6.exe as ignoring it.

## MM7

- **Live turn-queue transition cleanup.** A native turn trace followed by the baseline/new-game controls in one
  process can reach stale queued actor IDs in `TurnBased::End` during party creation. The exact order also crashes
  the identical pre-MM8-repair binary, while the three baseline controls together and the trace separately pass.
  The current MM8 extension repair does not fix this pre-existing edge. Natural UI reachability remains unproved.
  Resolve the teardown ordering before relying on this combined trace/new-game gate. The exact guarded reproducer
  and original/source/binary identities remain private on the SSD.

- **Native AI precision boundary.** The enemy AI audit corrects six confirmed contract discrepancies and covers
  all 264 native variants. Exact real-time morale percentage boundaries still need native FPU precision evidence:
  the original real-time code uses single-precision constants, while turn-based uses double-precision constants.
  Keep production thresholds unchanged until that evidence exists. See [enemy AI audit](mm7-audit.md#native-enemy-aggression-and-fleeing).

- **Minotaur visual follow-ups and class bonuses:** owner accepts armor and previously rejected weapon placement
  and dual wielding. The installed model/fitting pass has complete hidden catalogue and changed-frame review,
  with no blocking issue found. The revised result and gameplay portrait still need owner acceptance. Source uses
  compatible MM8 models and a fixed 80 percent body/equipment fit. MM7 has a separate race and hybrid class, the revised 73-point racial profile,
  Master Merchant/Repair access, Dwarf/Goblin gear compatibility and corrected off-hand rotation installed.
  Visual acceptance remains open.
  New MM6 Minotaurs receive +2 starting Endurance. Saved attributes remain unchanged.
  See [Minotaur follow-ups](minotaur-cleric.md#planned-mm7-follow-ups),
  [paperdoll rendering](../src/GUI/UI/UICharacter.cpp) and [creation rules](../src/Engine/Mods/MinotaurCleric.cpp).

- **Ordinary Mac acceptance.** The finite November 24–25 headless audit and recorded source-owned component/install
  gates pass. Current physical keyboard/mouse/focus/window/fullscreen and display behavior, heard media, visible mod
  enable/disable/relaunch, ordinary owner diagnostics, and long graphical play with installed save/reload and
  title succession remain open. See [MM7 audit](mm7-audit.md) and [playthrough verdict](mm7-playthrough-go-no-go.md).
- **Strange Temple exit.** Static owner-native review corroborates raw-coordinate handoff. The first settled native
  outdoor position remains unobserved. Keep the bounded current landing until that reference exists.
- **Native intent limits.** Reviewed trainer gates and Archer/Warrior Mage Disarm caps have native table/consumer
  support. Reviewed monster recovery/resistance and preference-count consumers support the preserved behavior.
  Description intent, unreviewed dynamic interactions and whole-program equivalence remain separate questions.
  These dispositions do not justify new eligibility rules, buff multipliers or target fanout.
- **Unmatched historical reports.** Inventory report #2068 is not exactly reproduced. Haunted Mansion's prior crash
  and malformed/localized texture data have distinct scopes. Temple of the Moon walking, jump and natural trap cases
  pass, while the reporter's exact location remains unknown. Old issue identifiers alone are not confirmed defects.
- **Owner mod and class play.** An actual owner All Artifacts/Storage transaction and a graphical Dragoon campaign
  remain unestablished. Headless and hidden coverage retain their recorded scope.

The read-only session mods panel is installed in `0c6f95bab`. See [session mods](mods-and-atlas.md#mm7-session-mods-panel).
Sunlight, wall-pressure-plate, scroll-exit, Zombie appearance and item-effect repairs are described in
[MM7 audit](mm7-audit.md). Source-owned personal Mac component acceptance is
complete. A fresh wrapper invocation and optional public-distribution review are separate activities, not new
mandatory headless acceptance gates.

## MM8

- **Failed destination-load recovery.** Every MM8 trip the player starts stages its departure at the departure
  autosave, and a destination that throws while loading rebuilds that departure. Map loads with nothing staged go to
  the Main Menu with a refusal. Those are the defeat respawn and the return from the ending. The tests fail a
  destination through a test seam after its loader has built it. No natural loader failure has been reproduced. WORLD-15 stays
  open until the focused tests and both fresh-process rollback chains have run green and their reverted fixes have
  been watched failing. See [travel departure](../src/Engine/MM8/MM8TravelDeparture.cpp) and
  [failure tests](../test/Bin/GameTest/GameTests_MM8TravelFailure.cpp).

- **Native morale precision.** Original MM8 real-time percentage comparisons use single-precision constants, while
  turn-based comparisons use double precision. The native x87 precision-control state at exact nominal integer
  equality is unresolved. Robust actual movement controls in both modes keep this reference limit distinct from
  target preference and faction behavior. See [actor AI](../src/Engine/Objects/Actor.cpp).

- **Remaining save/campaign scope.** The native-owner and save-boundary checkpoint at `1029176dc` closes sixteen
  fixed requirements with focused, fresh-process and headless CLI proof. Final guarded cross-title regression,
  enabled MM8 complements and scoped static checks pass. The inventory-extra, NPC payload, finite Inn/vendor and
  save/refusal predicates are resolved at that scope. Original-game imports, legitimate unsupported save states, full campaign and matching
  installed Mac input/media/long-play acceptance remain open. See [current accounting](mm8-status.md#completion-accounting)
  and [the evidence record](mm8-checklist-evidence.md).

- **First playtest delivery stop.** [MM8_FIRST_PLAYTEST_STOP](mm8-status.md#first-playtest-stop-flag) is
  COMPLETED. The owner finished the ordinary opening playtest and resumed development on December 5. Installed
  repair source `a2dad4d1a` replaces the playtested `2a2ba10e8` package after full regression and bounded installed
  acceptance. The 0.2 release acceptance is complete and the tag is published. The later December 12–13 100-outcome
  source milestone also completes, with installed replacement and owner-save changes outside its scope.

- **Opening UI playtest repairs.** The installed repair restores original MM8 chest composition and Close, native
  Inn roster/full equipped paperdolls, Arcomage cards and repeated-match input, held creation skill limits and
  three-title stat bonuses. Distinct surfaces pass hidden rendering/input checks. Bounded installed checks include
  actual Inn dismissal/inspection/rehiring and spellbook navigation. Native chest, Fortune popup, Arcomage and held
  help observations remain separate from their passing source-bound checks.

- **MM8 save-preview delivery.** Source `a844a4f4a` repairs image writing and native menu loading. Real-save hidden
  frames and fresh processes verify preview retention, image-free-save upgrades and bad-picture isolation from
  gameplay admission. The local 0.2 package now includes helper `821b393ee` with this repair. Its final source
  checks and native installed acceptance pass with the SSD unmounted. A newly written quicksave displays its real
  preview and reloads in a fresh process after normal quit. The installed preview-delivery gate is closed. See SAVE-20
  in the [full checklist](mm8-full-implementation-todo.md).

- **Malformed dialogue substitutions.** Complete two-decimal-digit MM8 fallback is corrected at `03b040648`.
  The shared parser still reads two bytes after a percent sign without checking length. The scoped owned formatter
  inputs contain no malformed or truncated substitution. Define a safe policy before accepting such input rather
  than claiming native malformed grammar. This does not block the verified ordinary history/merchant consumers.

- **Inactive-zero compatibility policy.** The default empty-fixed-slot correction skips absent recipients.
  With the correction disabled, the port permits inactive retained zero to receive mutations. Independent original
  Set/Add callee inspection shows an occupied-membership guard after the dispatcher's fallback. Decide whether to
  narrow this explicit compatibility extension in a separate reviewed change. Current behavior is unchanged.

- **Custom appearance admission.** Ordinary class files drive Inn admission, services, exact promotion and
  fresh-process continuation with native appearances. Explicit starting-form opt-ins also reach the first map
  through the creation picker and retain their saved state through fresh-process promotion continuation. Arbitrary
  model providers remain open. Detached scene recipes now preserve pose/fit order and physical item picking, with
  current-pose visibility checks. Live paperdoll projection and registered HUD portraits now consume exact selected
  providers. Ordinary equipment changes preflight copied body/detail projections and use the selected model's fits.
  The profile loader now includes appearance files, and creation selects registered art independently of explicit
  classes. Creation and Inn consumers pass copied-provider input/capture checks. Ordinary appearance files now pass
  separate-process creation, save, reload, equipment input, resave and a hidden retained-inventory capture. Saving
  and loading preflight every retained registered body, including inactive members, and refuse unusable fits before
  publication or backup substitution. Existing-character model changes, custom-recruit model selection and full
  per-item visual acceptance remain open. Creation layout is corrected in source and reviewed hidden captures.
  The owner reports creation-screen misalignment. Fresh source captures and focused input checks pass. A final
  backbuffer audit passes eight hidden modes and direct window-coordinate input. A reproduced upper-left scaling bug
  with larger internal resolutions is fixed by scoping creation to its native canvas, including disabled filtering.
  Comparison with the owner's observed build/display, fullscreen, Retina and higher-resolution gameplay remains
  open. Delivery `c18a5a9ff` includes the creation corrections and native creation renders correctly. Broader installed
  scale acceptance remains pending. See
  [the class checklist](mm8-full-implementation-todo.md#19-additional-custom-characters-and-class-registration).
- **Complete paperdoll acceptance.** The source has native MM8 layered equipment, five-member caches and explicit
  unavailable-body panels for the two extra face-table slots without supplied portrait or body art. Native item/pose/part
  contracts now derive from the selected table and body policy. A complete body/arm audit checks all 30 face-table
  slots in eight inventory views, plus all 24 creation previews. The 28 supplied bodies have their required parts.
  The two empty slots retain explicit unavailable-body panels when forced by the diagnostic. Preview fitting and
  cursor transparency are corrected. The main inventory frame now uses native grid and clipped-figure bounds,
  with exploration controls hidden and drawing/picking aligned. Character-record dismissal retains native and
  configured recruit bodies, and the inventory spell-target frame shares the native bounds. Stats, Skills and Awards
  have native panel alignment, matching hover/click regions and inspected hidden captures. Complete per-item visual
  fitting, platform scales, other inspection surfaces and installed creation-screen alignment still need acceptance. See
  [UICharacter.cpp](../src/GUI/UI/UICharacter.cpp) and [MM8 status](mm8-status.md).
- **Vanilla runtime foundation.** The installed title-locked MM8 candidate includes explicit native profiles and
  ordinary Atlas launch arguments. Source input journeys cover creation, recruitment, combat, services and
  fresh-process save continuation. Bounded installed input/save acceptance passes. Native imports, owner play and
  complete campaign branches remain open.
  See [MM8 status](mm8-status.md).
- **Payload and rules validation.** Production language, executable-table and map/binary-record readers pass local
  checks. Resource/audio providers use MM8 archive roles. Broader rule execution, media presentation and campaign
  behavior remain unverified. See [asset readiness](mm8-assets.md) and [data and rules](mm8-data-and-rules.md).
- **C5 text-table foundation.** C4 parsing and C5 map/transition/autonote, monster, hostility, house and spell readers
  are integrated. Remaining text tables stay active. The language
  name/header repair is complete in [LOD formats](../src/Library/LodFormats/LodFormats.cpp). Ordinary dialogue
  recruitment now has an authored quest-route control, and basic Inn hire/dismiss/rehire has input coverage.
  Complete recruit inspection, remaining runtime ID consumers, unresolved event execution and explicit localized-art
  bindings remain open.
- **Autonote persistence.** MM8 has separate runtime storage through note 300. MM6/MM7 retain their original 208 bits
  and the MM7 26-byte snapshot contract. Native MM8 Party capture and the whole-session codec compose all 300 notes.
  Remaining campaign/event completeness is tracked independently of this completed owner.
- **Date-trigger verification.** The source bank now owns registration, enablement, polling and full session
  persistence, with the recognized executable's operand behavior. The owned campaign script census finds no date
  instructions. Synthetic live-input and fresh-process bank checks pass at their recorded source checkpoints.
- **Implementation sequence.** The [full plan](mm8-implementation-plan.md) and [architecture](mm8-architecture.md)
  track roster identity, translated IDs, native-first save completeness and the remaining data/rule evidence gates.

## Platform and release

- **Complete campaign acceptance.** The installed `821b393ee` helper supports opening creation, recruitment,
  combat and durable port-produced saves with bounded native acceptance. It is not the former RAM-only preview.
  Full campaign, authored alternatives and ordinary long-play acceptance remain open. See [MM8 status](mm8-status.md).
- **Remaining native contracts.** Held travel-spell behavior, map-note writeback, guild/deadline branches and
  exact Hour of Power behavior retain their named evidence boundaries on the continuing MM8 branch.
  Native periodic timer ownership already exists. S24 setup-rounding precision is a narrower open oracle question.
- **Required mods and compatibility.** Remaining Fortune provider/paid-service continuation is the next bounded
  mod slice. Full artifact/storage, vendor, class/override and horseshoe delivery remain in the MM8 plan.
  Original-save continuation needs its lawful corpus and supported-state policy, independently of port-save journeys.
- **Presentation and evidence.** The first opening playtest and native UI repairs are complete bounded milestones.
  Extend the distinct-surface review and authored regional journeys, rather than rebuilding recruitment, notes,
  language readers or save foundations solely because an older page calls them missing.
- **Implementation sequence.** [MM8-R1 through R6](remaining-work-plan.md#mm8-remaining-order) summarizes the order.
  The detailed validation plan and fixed requirement IDs on `codex/mm8` retain their own acceptance predicates.


- **Diagnostics versus replay.** The passive rolling recorder is installed for all three titles with video disabled.
  It needs no Screen Recording or microphone permission. Full deterministic replay remains a separate capability.
  See [gameplay diagnostics](gameplay-diagnostics.md).
- **Lint scope.** Clang-tidy 22 is now available in an isolated local environment. The repository configuration and
  all nine changed MM7 panel translation units pass single-job analysis. A full-repository `check_tidy` run is not
  claimed.

## Source

- [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp), [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- [MM6ConsumableRules.h](../src/Engine/MM6/MM6ConsumableRules.h)
- [Actor.cpp](../src/Engine/Objects/Actor.cpp), [Character.cpp](../src/Engine/Objects/Character.cpp)
- [GUIWindow.cpp](../src/GUI/GUIWindow.cpp)
- [MM6CampaignChain.cpp](../test/Bin/GameTest/MM6CampaignChain.cpp)
- [GameTests_MM7Scrolls.cpp](../test/Bin/GameTest/GameTests_MM7Scrolls.cpp)
- [run_mm7_gameplay_harness.py](../tools/run_mm7_gameplay_harness.py)

See also: [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Releases](releases.md)
