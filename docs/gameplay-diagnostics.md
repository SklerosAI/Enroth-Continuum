# Gameplay diagnostics

The optional passive recorder retains a recent engine and process history for the bundled MM6, MM7 and MM8 helpers.

## Recording and retention

Enable **Record diagnostics** in Atlas before pressing Play. The setting applies to all three bundled titles.
The old MM7 diagnostic preference supplies the initial value until the shared toggle is changed. Video recording
is disabled. The recorder uses no screen or microphone capture and supplies no starting save or quest route.

Each launch creates a private session in its title's recording folder. The default is
`~/Library/Application Support/Enroth Continuum/Recordings/MM6`, `MM7` or `MM8`. An existing per-title destination
remains selected. Choosing a new common folder creates separate title folders beneath it. The launcher displays
all three paths. Earlier sessions and existing saves remain intact.

Two completed 60-second blocks plus the current block remain for each journal. After warmup this keeps at least the
last two minutes and at most three minutes. A shorter session retains its available history. The window freezes on
exit or crash. Only this session's expired chunks are removed. There is no automatic deletion of older sessions.

## What it contains

- Normalized keyboard, mouse, wheel, text, controller and window events, observed before engine consumers.
- GUI message enqueue, dequeue and clear operations with their numeric parameters.
- Semantic engine output requests, including sound, music and speech identifiers, and changed rendered GUI text.
- Per-frame interval and present timing, 2D draw counts and a draw summary hash.
- Numeric title, screen, map, party position and occupied character HP/MP samples, at most ten times per second.
- Emitted engine log messages at the unchanged configured log level, and stdout and stderr bytes from launch onward.
- Child executable and source identity, arguments, process identity, CPU/RSS samples and final exit or signal status.

Engine and supervisor streams include clock metadata for correlation. Stable runtime, state and GUI text context is
carried into new engine blocks. Raw stdout and stderr payloads use Base64 to preserve bytes and decoding boundaries.

This is diagnostic evidence. It does not contain pixels, audible output, all 3D draw commands, every internal variable
or a deterministic replay. Sound records describe requests rather than proof of audible playback. It does not create
save snapshots or copy macOS crash reports. Proprietary text and local paths can appear in private journals, so
recordings stay outside Git and public documentation.

## Bounds and failure handling

The engine writer uses an asynchronous bounded queue and three blocks capped at 32 MiB each. The supervisor keeps
three output blocks capped at 64 MiB each with a bounded pending queue. Process metadata and status files are small.
This bounds each running session, while retained sessions continue to consume space until the owner removes them.
Atlas refuses to start recording below its free-space floor or into protected profile, data, mod or backup paths.
The supervisor pins the prepared session's canonical path, volume, ownership and private marker.

Queue overflow, an oversized diagnostic record, unavailable storage or an unsupported observed payload marks the
record incomplete. Recording failure does not kill the game. A crash can leave a partial final JSONL line or the most
recent unflushed data. Inspect status before relying on a journal. A clean session requires the supervisor's final
complete state and the engine's stopped state with equal accepted and written sequence counts and no reported gap.

## Crash autosave

The journal holds no save, so a crash also writes the game into a dedicated save slot, `crashsave.mm7`,
`crashsave.ec6` or `crashsave.mm8`. The Load menu shows it as "Crash autosave" and the Save menu doesn't offer it.
Each crash replaces it through the title's own save path, and no other slot changes. Its previous contents become the
slot's backup, as with any other slot. There is no prompt.

The save runs when an exception escapes the game loop, on the game thread, after unwinding. It is skipped unless the
party is in play on the game screen, outside the Arena, with no menu open and no map change or load under way. The
title's own save rules apply on top of that, so MM8 also skips turn-based mode and unfinished actions, and MM6 skips a
session it can't save. Failed asserts, aborts and fatal signals such as a segmentation fault write no crash autosave.
Their handlers run on a broken process, where saving can block on a lock the crashing code holds. Trace playback and
game tests leave the crash autosave off.

## Source

- [Atlas recording policy](../launcher/DiagnosticRecording.swift), [launcher](../launcher/AtlasApp.swift)
- [Supervisor](../tools/engine_diagnostic_recording.py), [tooling controls](../tools/tests/test_engine_diagnostic_recording.py)
- [Engine observer](../src/Engine/Components/Diagnostics/EngineDiagnosticRecorder.cpp)
- [Rolling writer](../src/Library/Diagnostics/RollingDiagnosticWriter.cpp)
- [Crash autosave](../src/Engine/CrashAutosave.cpp)

See also: [Mods and Atlas](mods-and-atlas.md), [Testing](testing.md), [Source and privacy](source-and-privacy.md)
