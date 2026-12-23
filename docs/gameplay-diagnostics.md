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
`crashsave.ec6` or `crashsave.mm8`. Its Load-menu label is the current localized Autosave text prefixed by `(!)`.
The native header stores only the neutral `(!)` marker so translated labels cannot exceed its fixed byte limit.
The Save menu does not offer it. Each crash replaces it through the title's atomic save path, and no other slot is
selected. Its previous contents become the slot's backup. There is no prompt.

An exception escaping the game loop saves on the game thread after unwinding. The optional
`gameplay.fix_crash_autosave_on_abort`, on by default, also attempts that same slot when a fatal signal, assertion
or termination reaches the crash handler. Its watchdog thread is created during healthy game startup. Fatal entry
arms it before trace formatting or saving. A stalled attempt ends the process after the five-second deadline.
Normal game exit disarms and joins the watchdog. A reentrant fatal action is not entered again.

Crash saves remain best effort. The party must be in play on the game screen, outside the Arena, with no menu,
transition or load under way. The title's save rules still apply, including MM8 turn/action admission and MM6's
session limits. Existing atomic staging and validation can refuse a broken state without publishing it. An expired
watchdog exits immediately instead of waiting on broken locks. It does not guarantee that a corrupted gameplay
state is usable. Successful handler return retains the original fatal termination and crash report.

Trace playback and ordinary game tests do not arm fatal crash saves. Exact disposable fatal-profile tests opt in
explicitly. Existing platform exclusions, including Rosetta's abort-handler exclusion and Android's lack of these
handlers, still apply.

## Retained malformed MM8 saves

Opening MM8's Load menu moves fully read files with a malformed native envelope or header out of the active saves
folder, when `gameplay.fix_mm8_quarantine_damaged_saves` is enabled (the default). Each file is moved into its own
owner-only `quarantined-saves/save-NNNN` directory in the same profile, with a small local notice. The bytes are
checked before and after the move. A valid backup stays usable. Files are never deleted by this process.

Compatibility refusals, missing runtime resources, unreadable files and unclassified semantic failures are not
quarantined. The Save menu does not initiate quarantine. Atlas reports retained files when it starts or returns
from MM8 and offers Show File. Acknowledging that notice retains the save. The optional Fix with Claude scaffold
requires a new per-save review and explicit Send this save action. Without a configured CLI/destination it remains
disabled. Returned candidates stay separate and unvalidated. See [the launcher](../launcher/README.md#optional-per-save-mm8-repair-scaffold).

## Source

- [Atlas recording policy](../launcher/DiagnosticRecording.swift), [launcher](../launcher/AtlasApp.swift)
- [Supervisor](../tools/engine_diagnostic_recording.py), [tooling controls](../tools/tests/test_engine_diagnostic_recording.py)
- [Engine observer](../src/Engine/Components/Diagnostics/EngineDiagnosticRecorder.cpp)
- [Rolling writer](../src/Library/Diagnostics/RollingDiagnosticWriter.cpp)
- [Crash autosave](../src/Engine/CrashAutosave.cpp)

See also: [Mods and Atlas](mods-and-atlas.md), [Testing](testing.md), [Source and privacy](source-and-privacy.md)
